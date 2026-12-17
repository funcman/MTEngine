extern "C" {
#include <sproto.h>
}

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace {

// ---------------- binary emit helpers (mirror sprotoparser.lua pack*) ----------------

void appendU16(std::string & out, uint16_t v) {
    out.push_back(char(v & 0xffu));
    out.push_back(char((v >> 8) & 0xffu));
}

void appendU32(std::string & out, uint32_t v) {
    out.push_back(char(v & 0xffu));
    out.push_back(char((v >> 8) & 0xffu));
    out.push_back(char((v >> 16) & 0xffu));
    out.push_back(char((v >> 24) & 0xffu));
}

void appendValue(std::string & out, int v) {
    appendU16(out, uint16_t((v + 1) * 2));
}

void appendBlock(std::string & out, std::string_view data) {
    appendU32(out, uint32_t(data.size()));
    out.append(data);
}

// ---------------- schema text model ----------------

struct Field {
    std::string name;
    std::string typeName;
    int tag = 0;
    int line = 0;
    bool array = false;
    bool hasDecimal = false;    // integer(n) suffix
    int decimal = 0;
    bool hasKey = false;        // *type(key) suffix; empty key = auto map key
    std::string key;
};

struct TypeDecl {
    std::string name;               // simple name at this nesting level
    std::vector<Field> fields;      // declaration order
    std::vector<TypeDecl> nested;   // nested type declarations
    int line = 0;
};

struct ProtocolDecl {
    std::string name;
    int tag = 0;
    bool hasRequest = false;
    std::string request;
    bool hasResponse = false;
    std::string response;
    bool confirm = false;
    int line = 0;
};

struct Schema {
    std::vector<TypeDecl> types;
    std::vector<ProtocolDecl> protocols;
};

// ---------------- lexer ----------------

struct SourceError : std::runtime_error {
    SourceError(int line, const std::string & msg)
        : std::runtime_error(std::to_string(line) + ": " + msg) {}
};

class Lexer {
public:
    explicit Lexer(std::string_view text) : text_(text) {}

    void skipBlanks() {
        while (pos_ < text_.size()) {
            char c = text_[pos_];
            if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
                if (c == '\n') {
                    ++line_;
                }
                ++pos_;
            } else if (c == '#') {
                while (pos_ < text_.size() && text_[pos_] != '\n') {
                    ++pos_;
                }
            } else {
                break;
            }
        }
    }

    bool atEnd() {
        skipBlanks();
        return pos_ >= text_.size();
    }

    char peek() {
        skipBlanks();
        return pos_ < text_.size() ? text_[pos_] : '\0';
    }

    bool tryConsume(char c) {
        skipBlanks();
        if (pos_ < text_.size() && text_[pos_] == c) {
            ++pos_;
            return true;
        }
        return false;
    }

    void expect(char c) {
        if (!tryConsume(c)) {
            throw SourceError(line_, std::string("expected '") + c + "'");
        }
    }

    std::string word() {
        skipBlanks();
        if (pos_ >= text_.size() || !isAlpha(text_[pos_])) {
            throw SourceError(line_, "expected a name");
        }
        size_t begin = pos_++;
        while (pos_ < text_.size() && isAlnum(text_[pos_])) {
            ++pos_;
        }
        return std::string(text_.substr(begin, pos_ - begin));
    }

    std::string typeName() {
        std::string result = word();
        while (pos_ < text_.size() && text_[pos_] == '.') {
            ++pos_;
            if (pos_ >= text_.size() || !isAlpha(text_[pos_])) {
                throw SourceError(line_, "expected a name after '.'");
            }
            size_t begin = pos_++;
            while (pos_ < text_.size() && isAlnum(text_[pos_])) {
                ++pos_;
            }
            result.push_back('.');
            result.append(text_.substr(begin, pos_ - begin));
        }
        return result;
    }

    int number() {
        skipBlanks();
        size_t begin = pos_;
        while (pos_ < text_.size() && text_[pos_] >= '0' && text_[pos_] <= '9') {
            ++pos_;
        }
        if (pos_ == begin) {
            throw SourceError(line_, "expected a number");
        }
        return std::atoi(std::string(text_.substr(begin, pos_ - begin)).c_str());
    }

    int line() const {
        return line_;
    }

private:
    static bool isAlpha(char c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
    }

    static bool isAlnum(char c) {
        return isAlpha(c) || (c >= '0' && c <= '9');
    }

    std::string_view text_;
    size_t pos_ = 0;
    int line_ = 1;
};

// ---------------- parser ----------------

class Parser {
public:
    explicit Parser(std::string_view text) : lexer_(text) {}

    Schema parse() {
        Schema schema;
        while (!lexer_.atEnd()) {
            if (lexer_.peek() == '.') {
                schema.types.push_back(parseTypeDecl());
            } else {
                schema.protocols.push_back(parseProtocolDecl());
                for (TypeDecl & t : pendingInline_) {
                    schema.types.push_back(std::move(t));
                }
                pendingInline_.clear();
            }
        }
        return schema;
    }

private:
    Field parseField() {
        Field f;
        f.line = lexer_.line();
        f.name = lexer_.word();
        f.tag = lexer_.number();
        lexer_.expect(':');
        if (lexer_.tryConsume('*')) {
            f.array = true;
        }
        f.typeName = lexer_.typeName();
        if (lexer_.tryConsume('(')) {
            lexer_.skipBlanks();
            char c = lexer_.peek();
            if (c >= '0' && c <= '9') {
                f.hasDecimal = true;
                f.decimal = lexer_.number();
            } else if (c == ')') {
                f.hasKey = true;
            } else {
                f.hasKey = true;
                f.key = lexer_.word();
            }
            lexer_.expect(')');
        }
        return f;
    }

    TypeDecl parseTypeDecl() {
        lexer_.expect('.');
        TypeDecl t;
        t.line = lexer_.line();
        t.name = lexer_.word();
        TypeDecl body = parseTypeBody();
        t.fields = std::move(body.fields);
        t.nested = std::move(body.nested);
        return t;
    }

    TypeDecl parseTypeBody() {
        lexer_.expect('{');
        TypeDecl t;
        while (!lexer_.tryConsume('}')) {
            if (lexer_.atEnd()) {
                throw SourceError(lexer_.line(), "unexpected end of file inside a struct");
            }
            if (lexer_.peek() == '.') {
                t.nested.push_back(parseTypeDecl());
            } else {
                t.fields.push_back(parseField());
            }
        }
        return t;
    }

    ProtocolDecl parseProtocolDecl() {
        ProtocolDecl p;
        p.line = lexer_.line();
        p.name = lexer_.word();
        p.tag = lexer_.number();
        lexer_.expect('{');
        while (!lexer_.tryConsume('}')) {
            if (lexer_.atEnd()) {
                throw SourceError(lexer_.line(), "unexpected end of file inside a protocol");
            }
            std::string kind = lexer_.word();
            if (kind != "request" && kind != "response") {
                throw SourceError(lexer_.line(), "protocol member must be 'request' or 'response'");
            }
            bool isRequest = kind == "request";
            if ((isRequest && p.hasRequest) || (!isRequest && p.hasResponse)) {
                throw SourceError(lexer_.line(), "redefine " + kind + " in protocol " + p.name);
            }
            if (lexer_.peek() == '{') {
                // inline struct: registered as <protocol>.<kind>
                TypeDecl inlineType = parseTypeBody();
                inlineType.name = p.name + "." + kind;
                inlineType.line = lexer_.line();
                if (isRequest) {
                    p.hasRequest = true;
                    p.request = inlineType.name;
                } else {
                    p.hasResponse = true;
                    p.response = inlineType.name;
                }
                pendingInline_.push_back(std::move(inlineType));
            } else {
                std::string tn = lexer_.typeName();
                if (tn == "nil") {
                    if (!isRequest) {
                        p.confirm = true;
                    }
                } else if (isRequest) {
                    p.hasRequest = true;
                    p.request = tn;
                } else {
                    p.hasResponse = true;
                    p.response = tn;
                }
            }
        }
        return p;
    }

    Lexer lexer_;
    std::vector<TypeDecl> pendingInline_;
};

// ---------------- semantic resolve ----------------

struct ResolvedField {
    std::string name;
    int tag = 0;
    int buildin = -1;       // SPROTO_T* for buildin types, -1 for named types
    int typeId = -1;        // named type index
    bool hasExtra = false;  // decimal places or string binary flag
    int extra = 0;
    bool array = false;
    bool map = false;
    int key = -1;           // key field tag inside the subtype
    bool pendingKey = false;    // map key resolved in a second pass
    std::string keyName;        // key field name, empty = auto
    int line = 0;
};

struct ResolvedType {
    std::string name;
    std::vector<ResolvedField> fields;  // sorted by tag
    int line = 0;
};

struct ResolvedProtocol {
    std::string name;
    int tag = 0;
    int requestId = -1;
    int responseId = -1;
    bool confirm = false;
    int line = 0;
};

struct Resolved {
    std::vector<ResolvedType> types;
    std::vector<ResolvedProtocol> protocols;
};

class Resolver {
public:
    explicit Resolver(const Schema & schema) {
        flatten(schema.types, "");
        for (const TypeDecl & t : flattened_) {
            registerType(t);
        }
        protoDecls_ = &schema.protocols;
    }

    Resolved run() {
        for (size_t i = 0; i < flattened_.size(); ++i) {
            resolveType(int(i), flattened_[i]);
        }
        for (ResolvedType & t : out_.types) {
            for (ResolvedField & f : t.fields) {
                if (f.pendingKey) {
                    finalizeMapKey(t.name, f);
                }
            }
        }
        for (const ProtocolDecl & p : *protoDecls_) {
            resolveProtocol(p);
        }
        return std::move(out_);
    }

private:
    void flatten(const std::vector<TypeDecl> & list, const std::string prefix) {
        for (const TypeDecl & t : list) {
            std::string fullName = prefix.empty() ? t.name : prefix + "." + t.name;
            flattened_.push_back(t);
            flattened_.back().name = fullName;
            flattened_.back().line = t.line;
            flatten(t.nested, fullName);
        }
    }

    void registerType(const TypeDecl & t) {
        if (typeIds_.count(t.name) != 0) {
            throw SourceError(t.line, "redefined " + t.name);
        }
        typeIds_[t.name] = int(out_.types.size());
        out_.types.push_back(ResolvedType{t.name, {}, t.line});
    }

    // returns SPROTO_T* for buildins, or -2 - typeIndex for named types
    int resolveTypeName(const std::string & enclosing, const std::string & raw, int line) const {
        static const std::unordered_map<std::string, int> buildin{
            {"integer", 0}, {"boolean", 1}, {"string", 2}, {"binary", 2}, {"double", 3},
        };
        auto it = buildin.find(raw);
        if (it != buildin.end()) {
            return it->second;
        }
        std::string scope = enclosing;
        for (;;) {
            std::string cand = scope.empty() ? raw : scope + "." + raw;
            auto found = typeIds_.find(cand);
            if (found != typeIds_.end()) {
                return -2 - found->second;
            }
            size_t dot = scope.rfind('.');
            if (dot == std::string::npos) {
                break;
            }
            scope = scope.substr(0, dot);
        }
        auto found = typeIds_.find(raw);
        if (found != typeIds_.end()) {
            return -2 - found->second;
        }
        throw SourceError(line, "Undefined type " + raw + " in " + enclosing);
    }

    void resolveType(int index, const TypeDecl & t) {
        ResolvedType & rt = out_.types[size_t(index)];
        std::unordered_map<std::string, int> names;
        std::unordered_map<int, int> tags;
        for (const Field & f : t.fields) {
            if (names.count(f.name) != 0) {
                throw SourceError(f.line, "redefine " + f.name + " in type " + rt.name);
            }
            names[f.name] = 1;
            if (tags.count(f.tag) != 0) {
                throw SourceError(f.line, "redefine tag " + std::to_string(f.tag) + " in type " + rt.name);
            }
            tags[f.tag] = 1;

            ResolvedField rf;
            rf.name = f.name;
            rf.tag = f.tag;
            rf.line = f.line;
            rf.array = f.array;
            int encoded = resolveTypeName(rt.name, f.typeName, f.line);
            if (encoded >= 0) {
                rf.buildin = encoded;
            } else {
                rf.typeId = -2 - encoded;
            }

            if (f.hasDecimal) {
                if (rf.buildin != 0) {
                    throw SourceError(f.line, "decimal suffix requires 'integer' in type " + rt.name);
                }
                rf.hasExtra = true;
                rf.extra = f.decimal;
            } else if (f.hasKey) {
                if (!rf.array || rf.typeId < 0) {
                    throw SourceError(f.line, "map key requires an array of a declared type in " + t.name);
                }
                // subtype fields may not be resolved yet; validate in finalizeMapKey
                rf.pendingKey = true;
                rf.keyName = f.key;
            } else if (rf.buildin == 2 && f.typeName == "binary") {
                rf.hasExtra = true;
                rf.extra = 1;
            }
            rt.fields.push_back(std::move(rf));
        }
        std::sort(rt.fields.begin(), rt.fields.end(),
            [](const ResolvedField & a, const ResolvedField & b) { return a.tag < b.tag; });
    }

    void finalizeMapKey(const std::string & typeName, ResolvedField & f) {
        const ResolvedType & sub = out_.types[size_t(f.typeId)];
        if (f.keyName.empty()) {
            if (sub.fields.size() != 2) {
                throw SourceError(f.line, "Invalid map definition: " + f.name + ", must only have two fields");
            }
            const ResolvedField & minField = sub.fields[0].tag < sub.fields[1].tag ? sub.fields[0] : sub.fields[1];
            if (minField.buildin < 0) {
                throw SourceError(f.line, "Invalid map index :" + minField.name);
            }
            f.key = minField.tag;
            f.map = true;
        } else {
            auto it = std::find_if(sub.fields.begin(), sub.fields.end(),
                [&f](const ResolvedField & sf) { return sf.name == f.keyName; });
            if (it == sub.fields.end() || it->buildin < 0) {
                throw SourceError(f.line, "Invalid map index :" + f.keyName);
            }
            f.key = it->tag;
        }
    }

    void resolveProtocol(const ProtocolDecl & p) {
        if (protoTags_.count(p.tag) != 0) {
            throw SourceError(p.line, "redefined protocol tag " + std::to_string(p.tag) + " at " + p.name);
        }
        protoTags_[p.tag] = 1;
        ResolvedProtocol rp;
        rp.name = p.name;
        rp.tag = p.tag;
        rp.confirm = p.confirm;
        rp.line = p.line;
        if (p.hasRequest) {
            auto it = typeIds_.find(p.request);
            if (it == typeIds_.end()) {
                throw SourceError(p.line, "Protocol " + p.name + " request type " + p.request + " not found");
            }
            rp.requestId = it->second;
        }
        if (p.hasResponse) {
            auto it = typeIds_.find(p.response);
            if (it == typeIds_.end()) {
                throw SourceError(p.line, "Protocol " + p.name + " response type " + p.response + " not found");
            }
            rp.responseId = it->second;
        }
        out_.protocols.push_back(std::move(rp));
    }

    std::vector<TypeDecl> flattened_;
    std::vector<ProtocolDecl> const * protoDecls_ = nullptr;
    std::unordered_map<std::string, int> typeIds_;
    std::unordered_map<int, int> protoTags_;
    Resolved out_;
};

// ---------------- emit (mirror sprotoparser.lua packgroup/packtype/packfield/packproto) ----------------

std::string packField(const ResolvedField & f) {
    std::string body;
    int fn = 4 + (f.array ? 1 : 0) + (f.key >= 0 ? 1 : 0) + (f.map ? 1 : 0);
    appendU16(body, uint16_t(fn));
    appendU16(body, 0);                     // name (tag 0, data ref)
    if (f.buildin >= 0) {
        appendValue(body, f.buildin);       // buildin (tag 1)
        if (f.hasExtra) {
            appendValue(body, f.extra);     // decimal / binary (tag 2)
        } else {
            appendU16(body, 1);             // skip (tag 2)
        }
    } else {
        appendU16(body, 1);                 // skip buildin (tag 1)
        appendValue(body, f.typeId);        // type index (tag 2)
    }
    appendValue(body, f.tag);               // tag (tag 3)
    if (f.array) {
        appendValue(body, 1);               // array = true (tag 4)
    }
    if (f.key >= 0) {
        appendValue(body, f.key);           // key (tag 5)
    }
    if (f.map) {
        appendValue(body, 1);               // map (tag 6)
    }
    appendBlock(body, f.name);
    std::string out;
    appendU32(out, uint32_t(body.size()));
    out += body;
    return out;
}

std::string packType(const ResolvedType & t) {
    std::string fields;
    for (const ResolvedField & f : t.fields) {
        fields += packField(f);
    }
    std::string body;
    if (t.fields.empty()) {
        appendU16(body, 1);
        appendU16(body, 0);                 // name (data ref)
    } else {
        appendU16(body, 2);
        appendU16(body, 0);                 // name (data ref)
        appendU16(body, 0);                 // fields (data ref)
    }
    appendBlock(body, t.name);
    if (!t.fields.empty()) {
        appendBlock(body, fields);
    }
    std::string out;
    appendU32(out, uint32_t(body.size()));
    out += body;
    return out;
}

std::string packProtocol(const ResolvedProtocol & p) {
    bool hasResponse = p.responseId >= 0;
    bool hasSub = p.requestId >= 0 || hasResponse || p.confirm;
    int fn = 2;                             // name + tag only
    if (hasSub) {
        fn = hasResponse ? 4 : (p.confirm ? 5 : 3);
    }
    std::string body;
    appendU16(body, uint16_t(fn));
    appendU16(body, 0);                     // name (tag 0, data ref)
    appendValue(body, p.tag);               // tag (tag 1)
    if (hasSub) {
        if (p.requestId >= 0) {
            appendValue(body, p.requestId); // request (tag 2)
        } else {
            appendU16(body, 1);             // skip request (tag 2)
        }
        if (hasResponse) {
            appendValue(body, p.responseId);    // response (tag 3)
        } else if (p.confirm) {
            appendU16(body, 1);             // skip response (tag 3)
            appendValue(body, 1);           // confirm = true (tag 4)
        }
    }
    appendBlock(body, p.name);
    std::string out;
    appendU32(out, uint32_t(body.size()));
    out += body;
    return out;
}

std::string packGroup(const Resolved & r) {
    std::string types;
    for (const ResolvedType & t : r.types) {
        types += packType(t);
    }
    std::string protocols;
    for (const ResolvedProtocol & p : r.protocols) {
        protocols += packProtocol(p);
    }
    std::string out;
    if (r.protocols.empty()) {
        appendU16(out, 1);
        appendU16(out, 0);                  // types (data ref)
        appendBlock(out, types);
    } else {
        appendU16(out, 2);
        appendU16(out, 0);                  // types (data ref)
        appendU16(out, 0);                  // protocols (data ref)
        appendBlock(out, types);
        appendBlock(out, protocols);
    }
    return out;
}

// ---------------- verify ----------------

void verifyBlob(const std::string & blob, const Resolved & r) {
    struct sproto * sp = sproto_create(blob.data(), blob.size());
    if (sp == NULL) {
        throw std::runtime_error("generated bundle rejected by sproto_create");
    }
    for (const ResolvedType & t : r.types) {
        if (sproto_type(sp, t.name.c_str()) == NULL) {
            sproto_release(sp);
            throw std::runtime_error("generated bundle is missing type " + t.name);
        }
    }
    for (const ResolvedProtocol & p : r.protocols) {
        if (sproto_prototag(sp, p.name.c_str()) != p.tag) {
            sproto_release(sp);
            throw std::runtime_error("generated bundle is missing protocol " + p.name);
        }
    }
    sproto_release(sp);
}

}  // namespace

int main(int argc, char * argv[]) {
    const char * inputPath = NULL;
    std::string outputPath;
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "-o") == 0) {
            if (i + 1 >= argc) {
                std::fprintf(stderr, "usage: mt_sprotoc <input.sproto> [-o <output.spb>]\n");
                return 1;
            }
            outputPath = argv[++i];
        } else if (inputPath == NULL) {
            inputPath = argv[i];
        } else {
            std::fprintf(stderr, "usage: mt_sprotoc <input.sproto> [-o <output.spb>]\n");
            return 1;
        }
    }
    if (inputPath == NULL) {
        std::fprintf(stderr, "usage: mt_sprotoc <input.sproto> [-o <output.spb>]\n");
        return 1;
    }
    if (outputPath.empty()) {
        outputPath = inputPath;
        size_t slash = outputPath.find_last_of("/\\");
        size_t dot = outputPath.rfind('.');
        if (dot != std::string::npos && (slash == std::string::npos || dot > slash)) {
            outputPath.resize(dot);
        }
        outputPath += ".spb";
    }

    FILE * in = std::fopen(inputPath, "rb");
    if (in == NULL) {
        std::fprintf(stderr, "error: cannot open %s\n", inputPath);
        return 1;
    }
    std::string text;
    char buffer[4096];
    size_t n;
    while ((n = std::fread(buffer, 1, sizeof(buffer), in)) > 0) {
        text.append(buffer, n);
    }
    bool readError = std::ferror(in) != 0;
    std::fclose(in);
    if (readError) {
        std::fprintf(stderr, "error: failed to read %s\n", inputPath);
        return 1;
    }

    try {
        Parser parser(text);
        Schema schema = parser.parse();
        Resolver resolver(schema);
        Resolved resolved = resolver.run();
        std::string blob = packGroup(resolved);
        verifyBlob(blob, resolved);

        FILE * outFile = std::fopen(outputPath.c_str(), "wb");
        if (outFile == NULL) {
            std::fprintf(stderr, "error: cannot open %s for writing\n", outputPath.c_str());
            return 1;
        }
        size_t written = std::fwrite(blob.data(), 1, blob.size(), outFile);
        int writeError = std::fclose(outFile);
        if (written != blob.size() || writeError != 0) {
            std::fprintf(stderr, "error: failed to write %s\n", outputPath.c_str());
            return 1;
        }
        std::printf("%s: %zu types, %zu protocols, %zu bytes -> %s\n",
            inputPath, resolved.types.size(), resolved.protocols.size(), blob.size(), outputPath.c_str());
    } catch (const std::exception & e) {
        std::fprintf(stderr, "error: %s: %s\n", inputPath, e.what());
        return 2;
    }
    return 0;
}
