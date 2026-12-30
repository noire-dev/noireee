// falling rain drops, no vertex buffer: everything comes from gl_VertexID
uniform mat4 u_ViewProjection;
uniform vec3 u_ViewOrigin;
uniform float u_Time;
uniform vec4 u_RainBox;     // x = radius, y = height, z = fall speed, w = streak length
uniform vec2 u_RainWind;
uniform vec2 u_RainSize;    // x = width, y = opacity
uniform sampler2DShadow u_RainDepth;
uniform mat4 u_RainMvp;

varying vec3 var_Color;     // x = across, y = along, z = alpha

float hash11(float p)
{
	p = fract(p * 0.1031);
	p *= p + 33.33;
	p *= p + p;
	return fract(p);
}

void main()
{
	int id = gl_VertexID / 6;
	int corner = gl_VertexID - id * 6;
	float n = float(id);

	float size = u_RainBox.x * 2.0;
	float height = u_RainBox.y;
	vec3 velocity = vec3(u_RainWind, -u_RainBox.z * (0.85 + 0.3 * hash11(n + 0.7)));

	// drops live in the world and wrap around the camera
	vec3 p;
	p.x = hash11(n + 1.3) * size + velocity.x * u_Time;
	p.y = hash11(n + 2.9) * size + velocity.y * u_Time;
	p.z = hash11(n + 4.1) * height + velocity.z * u_Time;
	vec3 center = u_ViewOrigin + vec3(0.0, 0.0, height * 0.2);
	vec3 extent = vec3(size, size, height);
	p = mod(p - center, extent) - extent * 0.5 + center;

	// nothing under roofs
	vec4 rp = u_RainMvp * vec4(p, 1.0);
	vec3 st = rp.xyz / rp.w * 0.5 + 0.5;
	float open = 1.0;
	if (st.x > 0.0 && st.x < 1.0 && st.y > 0.0 && st.y < 1.0)
		open = textureLod(u_RainDepth, vec3(st.xy, st.z - 0.001), 0.0);

	vec3 along = normalize(velocity);
	vec3 side = normalize(cross(along, p - u_ViewOrigin));

	float u = (corner == 1 || corner == 2 || corner == 4) ? 1.0 : -1.0;
	float v = (corner == 2 || corner == 4 || corner == 5) ? 1.0 : 0.0;

	vec3 pos = p + side * u * u_RainSize.x - along * v * u_RainBox.w;

	float distance_ = length(p - u_ViewOrigin);
	float fade = smoothstep(48.0, 160.0, distance_) * (1.0 - smoothstep(u_RainBox.x * 0.6, u_RainBox.x, distance_));

	var_Color = vec3(u, v, u_RainSize.y * fade);
	gl_Position = (open > 0.5) ? u_ViewProjection * vec4(pos, 1.0) : vec4(2.0, 2.0, 2.0, 1.0);
}
