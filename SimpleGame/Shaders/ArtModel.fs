#version 330 core
in vec4 tint;
in vec3 glow;
in vec3 worldNormal;
in vec2 modelGround;
uniform int footprintShape;
uniform float footprintUnits;
uniform vec4 footprintParameters, footprintBounds;
uniform bool linearScene;
uniform bool linearMaterial;
out vec4 result;
void main()
{
    if (footprintShape != 0)
    {
        vec2 p = modelGround * footprintUnits;
        float radius = footprintParameters.x, reach = footprintParameters.y;
        vec2 aim = footprintParameters.zw;
        float distance = length(p);
        float forward = dot(p, aim);
        float side = p.x*aim.y - p.y*aim.x;
        bool inside = true;
        if (footprintShape == 1) inside = distance <= radius;
        if (footprintShape == 2) inside = forward >= 0 && forward <= reach && abs(side) <= radius;
        if (footprintShape == 3) inside = distance <= reach && forward >= distance*cos(radius);
        if (footprintShape == 4) inside = (abs(p.x) <= radius && abs(p.y) <= reach)
                                      || (abs(p.y) <= radius && abs(p.x) <= reach);
        if (footprintShape == 5) inside = distance >= radius && distance <= reach;
        if (footprintShape == 6) inside = distance > radius;
        if (!inside || p.x < footprintBounds.x || p.y < footprintBounds.y
                    || p.x > footprintBounds.z || p.y > footprintBounds.w)
            discard;
    }
    float lengthN = length(worldNormal);
    vec3 normal = lengthN > .000001 ? worldNormal/lengthN : vec3(0,1,0);
    float light = .48 + .52*max(0,dot(normal,vec3(.3,.85,.4)));
    vec3 rgb = tint.rgb*light;
    if (linearScene && !linearMaterial)
        rgb = mix(rgb/12.92,pow((rgb+.055)/1.055,vec3(2.4)),step(vec3(.04045),rgb));
    result = vec4(rgb+glow,tint.a);
}
