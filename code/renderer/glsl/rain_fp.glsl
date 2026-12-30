varying vec3 var_Color;     // x = across, y = along, z = alpha

void main()
{
	float alpha = var_Color.z * (1.0 - abs(var_Color.x)) * (1.0 - var_Color.y * 0.7);
	gl_FragColor = vec4(0.75, 0.8, 0.9, alpha);
}
