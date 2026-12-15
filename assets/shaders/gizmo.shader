Shader "MTEngine/Gizmo" {
    Properties {
    }
    State {
        Cull = None;
        DepthTest = false;
        DepthWrite = false;
    }
    Pass {
        VS = VertexMain;
        PS = FragmentMain;

        struct V2F {
            float4 position : SV_Position;
            float3 color : COLOR0;
        };

        V2F VertexMain(float4 vertex : POSITION) {
            static const float3 colors[] = {
                float3(244, 90, 98), float3(108, 213, 98), float3(93, 158, 255),
                float3(255, 223, 115), float3(20, 23, 30)
            };
            V2F output;
            output.position = float4(vertex.xy, 0.0, 1.0);
            output.color = colors[(uint)vertex.z] / 255.0;
            return output;
        }

        float4 FragmentMain(V2F input) : SV_Target {
            return float4(input.color, 1.0);
        }
    }
}
