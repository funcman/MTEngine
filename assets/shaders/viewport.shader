Shader "MTEngine/Viewport" {
    Properties {
        uCamera (CBV, b0) { float4 projection; }
    }
    State {
        Cull = None;
        DepthTest = true;
        DepthWrite = true;
    }
    Pass {
        VS = VertexMain;
        PS = FragmentMain;

        struct V2F {
            float4 position : SV_Position;
            float shade : TEXCOORD0;
        };

        V2F VertexMain(float4 vertex : POSITION) {
            V2F output;
            float viewDepth = -vertex.z;
            output.position = float4(vertex.xy * uCamera.projection.xy,
                                     viewDepth * uCamera.projection.z + uCamera.projection.w,
                                     viewDepth);
            output.shade = vertex.w;
            return output;
        }

        float4 FragmentMain(V2F input) : SV_Target {
            float3 color = input.shade < 0.0 ? float3(0.32, 0.61, 0.86) : float3(0.86, 0.55, 0.29);
            return float4(color * abs(input.shade), 1.0);
        }
    }
}
