#!/usr/bin/env bash
set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd -P)"
build="$root/build"
qt_prefix=""
clean=0
allClean=0

for argument in "$@"; do
    case "$argument" in
        -Clean|--clean)
            clean=1
            ;;
        -AllClean|--all-clean)
            allClean=1
            ;;
        -*)
            printf 'Unknown option: %s\n' "$argument" >&2
            exit 1
            ;;
        *)
            if [[ -n "$qt_prefix" ]]; then
                printf 'Expected only one Qt installation prefix.\n' >&2
                exit 1
            fi
            qt_prefix="$argument"
            ;;
    esac
done

if (( clean || allClean )); then
    outputPaths=("$build" "$root/bin" "$root/lib")
    for path in "${outputPaths[@]}"; do
        if [[ -L "$path" || ( -e "$path" && ! -d "$path" ) ]]; then
            printf 'Expected a regular build directory: %s\n' "$path" >&2
            exit 1
        fi
    done

    if [[ -n "$qt_prefix" ]]; then
        qtPath="${qt_prefix%/}"
        if [[ "$qtPath" != /* ]]; then
            qtPath="$(pwd -P)/${qtPath#./}"
        fi
        if [[ "$qtPath" == "$build/qt" ]]; then
            qt_prefix=""
        elif [[ -d "$qt_prefix" ]]; then
            qtPath="$(cd -- "$qt_prefix" && pwd -P)"
            if [[ "$qtPath" == "$build/qt" ]]; then
                qt_prefix=""
            else
                qt_prefix="$qtPath"
            fi
        fi
        if [[ -n "$qt_prefix" ]]; then
            for path in "${outputPaths[@]}"; do
                if [[ "$qtPath" == "$path" || "$qtPath" == "$path/"* ]]; then
                    printf 'The supplied Qt installation would be removed by the clean: %s\n' "$qtPath" >&2
                    exit 1
                fi
            done
        fi
    fi

    if (( allClean )); then
        submoduleChanges="$(git -C "$root" submodule --quiet foreach --recursive 'git status --porcelain --untracked-files=normal --ignore-submodules=none')"
        changedRevisions="$(git -C "$root" submodule status --recursive | sed -n '/^[+U]/p')"
        if [[ -n "$submoduleChanges" || -n "$changedRevisions" ]]; then
            printf '%s\n%s\n%s\n' 'Submodules have local changes or different revisions. AllClean stopped.' \
                "$submoduleChanges" "$changedRevisions" >&2
            exit 1
        fi

        git -C "$root" submodule deinit --all
    fi

    rm -rf -- "${outputPaths[@]}"
fi

git -C "$root" submodule update --init --recursive

if [[ -z "$qt_prefix" ]]; then
    qt_source="$root/3rd/qtbase"
    if [[ ! -f "$qt_source/CMakeLists.txt" ]]; then
        echo "Provide a Qt 6.8.5 installation prefix or initialize 3rd/qtbase." >&2
        exit 1
    fi
    qt_prefix="$build/qt"
    cmake -Wno-deprecated -S "$qt_source" -B "$build/qtbase" -G Ninja \
        -DCMAKE_BUILD_TYPE=Release "-DCMAKE_INSTALL_PREFIX=$qt_prefix" \
        -DQT_BUILD_TESTS=OFF -DQT_BUILD_EXAMPLES=OFF
    cmake --build "$build/qtbase"
    cmake --install "$build/qtbase"
fi

cmake -Wno-deprecated -S "$root" -B "$build/engine" -G Ninja \
    -DCMAKE_BUILD_TYPE=Release "-DCMAKE_PREFIX_PATH=$qt_prefix"
cmake --build "$build/engine"
