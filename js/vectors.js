// Shared value types used by the engine <-> QVM bridge.
// These are ordinary JS objects with stable typed prototypes; the native bridge
// recognizes the prototype marker and copies their components into C values.
function Vector3(x, y, z) {
    if (!(this instanceof Vector3)) return new Vector3(x, y, z);
    this.x = Number(x) || 0;
    this.y = Number(y) || 0;
    this.z = Number(z) || 0;
}
Object.defineProperty(Vector3.prototype, "__noireVectorType", { value: 3 });
Vector3.prototype.set = function (x, y, z) {
    if (x instanceof Vector3) { this.x = x.x; this.y = x.y; this.z = x.z; }
    else { this.x = Number(x) || 0; this.y = Number(y) || 0; this.z = Number(z) || 0; }
    return this;
};
Vector3.prototype.clone = function () { return new Vector3(this.x, this.y, this.z); };
Vector3.prototype.add = function (v) { this.x += v.x; this.y += v.y; this.z += v.z; return this; };
Vector3.prototype.subtract = function (v) { this.x -= v.x; this.y -= v.y; this.z -= v.z; return this; };
Vector3.prototype.scale = function (s) { this.x *= s; this.y *= s; this.z *= s; return this; };
Vector3.prototype.dot = function (v) { return this.x * v.x + this.y * v.y + this.z * v.z; };
Vector3.prototype.cross = function (v) {
    return new Vector3(this.y * v.z - this.z * v.y,
                       this.z * v.x - this.x * v.z,
                       this.x * v.y - this.y * v.x);
};
Vector3.prototype.lengthSquared = function () { return this.dot(this); };
Vector3.prototype.length = function () { return Math.sqrt(this.lengthSquared()); };
Vector3.prototype.normalize = function () {
    var length = this.length();
    if (length > 0) this.scale(1 / length);
    return this;
};
Vector3.prototype.normalized = function () { return this.clone().normalize(); };
Vector3.prototype.toString = function () { return this.x + " " + this.y + " " + this.z; };

function Vector4(x, y, z, w) {
    if (!(this instanceof Vector4)) return new Vector4(x, y, z, w);
    this.x = Number(x) || 0;
    this.y = Number(y) || 0;
    this.z = Number(z) || 0;
    this.w = Number(w) || 0;
}
Object.defineProperty(Vector4.prototype, "__noireVectorType", { value: 4 });
Vector4.prototype.set = function (x, y, z, w) {
    if (x instanceof Vector4) { this.x = x.x; this.y = x.y; this.z = x.z; this.w = x.w; }
    else { this.x = Number(x) || 0; this.y = Number(y) || 0; this.z = Number(z) || 0; this.w = Number(w) || 0; }
    return this;
};
Vector4.prototype.clone = function () { return new Vector4(this.x, this.y, this.z, this.w); };
Vector4.prototype.add = function (v) { this.x += v.x; this.y += v.y; this.z += v.z; this.w += v.w; return this; };
Vector4.prototype.subtract = function (v) { this.x -= v.x; this.y -= v.y; this.z -= v.z; this.w -= v.w; return this; };
Vector4.prototype.scale = function (s) { this.x *= s; this.y *= s; this.z *= s; this.w *= s; return this; };
Vector4.prototype.dot = function (v) { return this.x * v.x + this.y * v.y + this.z * v.z + this.w * v.w; };
Vector4.prototype.lengthSquared = function () { return this.dot(this); };
Vector4.prototype.length = function () { return Math.sqrt(this.lengthSquared()); };
Vector4.prototype.normalize = function () { var n = this.length(); if (n > 0) this.scale(1 / n); return this; };
Vector4.prototype.normalized = function () { return this.clone().normalize(); };
Vector4.prototype.toString = function () { return this.x + " " + this.y + " " + this.z + " " + this.w; };
