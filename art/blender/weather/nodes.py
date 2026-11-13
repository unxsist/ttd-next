"""A small expression builder for shader node trees, so a recipe reads like its formulas.

    b = B(node_tree)
    g = b.sat(b.mul(mask_r, b.add(0.6, b.mul(0.8, gr))))
    col = b.mixc(col, tint, g)

Every argument is a socket or a number (colours: a socket or a 3- or 4-tuple). Every method returns an output socket.
"""
import bpy

_Socket = bpy.types.NodeSocket


class B:
    def __init__(self, nt):
        self.nt = nt
        self.n = 0

    # ------------------------------------------------------------ plumbing
    def node(self, kind, **props):
        n = self.nt.nodes.new(kind)
        self.n += 1
        n.location = (220 * (self.n % 40), -180 * (self.n // 40))
        for k, v in props.items():
            setattr(n, k, v)
        return n

    def put(self, sock, v):
        if isinstance(v, _Socket):
            self.nt.links.new(v, sock)
        elif v is not None:
            if sock.type == "RGBA" and not hasattr(v, "__len__"):
                v = (v, v, v, 1.0)
            elif sock.type == "RGBA" and len(v) == 3:
                v = (v[0], v[1], v[2], 1.0)
            elif sock.type == "VECTOR" and not hasattr(v, "__len__"):
                v = (v, v, v)
            sock.default_value = v

    # ------------------------------------------------------------ scalars
    def m(self, op, a, b=None, c=None, clamp=False):
        n = self.node("ShaderNodeMath", operation=op, use_clamp=clamp)
        self.put(n.inputs[0], a)
        if b is not None:
            self.put(n.inputs[1], b)
        if c is not None:
            self.put(n.inputs[2], c)
        return n.outputs[0]

    def add(self, a, b, *more):
        r = self.m("ADD", a, b)
        for x in more:
            r = self.m("ADD", r, x)
        return r

    def sub(self, a, b):
        return self.m("SUBTRACT", a, b)

    def mul(self, a, b, *more):
        r = self.m("MULTIPLY", a, b)
        for x in more:
            r = self.m("MULTIPLY", r, x)
        return r

    def div(self, a, b):
        return self.m("DIVIDE", a, b)

    def pow(self, a, b):
        return self.m("POWER", self.m("MAXIMUM", a, 0.0), b)

    def min(self, a, b):
        return self.m("MINIMUM", a, b)

    def max(self, a, b):
        return self.m("MAXIMUM", a, b)

    def abs(self, a):
        return self.m("ABSOLUTE", a)

    def sat(self, a):
        return self.m("ADD", a, 0.0, clamp=True)

    def inv(self, a):
        return self.m("SUBTRACT", 1.0, a)

    def gt(self, a, b):
        return self.m("GREATER_THAN", a, b)

    def fract(self, a):
        return self.m("FRACT", a)

    def ss(self, lo, hi, x):
        """smoothstep(lo, hi, x)"""
        n = self.node("ShaderNodeMapRange", interpolation_type="SMOOTHSTEP")
        self.put(n.inputs["Value"], x)
        self.put(n.inputs["From Min"], lo)
        self.put(n.inputs["From Max"], hi)
        n.inputs["To Min"].default_value = 0.0
        n.inputs["To Max"].default_value = 1.0
        return n.outputs["Result"]

    def lin(self, lo, hi, x):
        """saturate((x - lo) / (hi - lo))"""
        n = self.node("ShaderNodeMapRange", interpolation_type="LINEAR", clamp=True)
        self.put(n.inputs["Value"], x)
        self.put(n.inputs["From Min"], lo)
        self.put(n.inputs["From Max"], hi)
        n.inputs["To Min"].default_value = 0.0
        n.inputs["To Max"].default_value = 1.0
        return n.outputs["Result"]

    def mix(self, a, b, t):
        """lerp of two numbers"""
        n = self.node("ShaderNodeMix", data_type="FLOAT", clamp_factor=True)
        self.put(n.inputs[0], t)
        self.put(n.inputs[2], a)
        self.put(n.inputs[3], b)
        return n.outputs[0]

    # ------------------------------------------------------------ colours and vectors
    def mixc(self, a, b, t, blend="MIX"):
        """lerp of two colours (or another blend type)"""
        n = self.node("ShaderNodeMix", data_type="RGBA", blend_type=blend, clamp_factor=True)
        self.put(n.inputs[0], t)
        self.put(n.inputs[6], a)
        self.put(n.inputs[7], b)
        return n.outputs[2]

    def mulc(self, a, b, t=1.0):
        return self.mixc(a, b, t, "MULTIPLY")

    def scalec(self, col, k):
        n = self.node("ShaderNodeVectorMath", operation="SCALE")
        self.put(n.inputs[0], col)
        self.put(n.inputs[3], k)
        return n.outputs[0]

    def luma(self, col):
        n = self.node("ShaderNodeRGBToBW")
        self.put(n.inputs[0], col)
        return n.outputs[0]

    def rgb(self, r, g, b):
        n = self.node("ShaderNodeCombineColor")
        self.put(n.inputs[0], r)
        self.put(n.inputs[1], g)
        self.put(n.inputs[2], b)
        return n.outputs[0]

    def xyz(self, x, y, z=0.0):
        n = self.node("ShaderNodeCombineXYZ")
        self.put(n.inputs[0], x)
        self.put(n.inputs[1], y)
        self.put(n.inputs[2], z)
        return n.outputs[0]

    def sep(self, v):
        n = self.node("ShaderNodeSeparateXYZ")
        self.put(n.inputs[0], v)
        return n.outputs[0], n.outputs[1], n.outputs[2]

    def sepc(self, c):
        n = self.node("ShaderNodeSeparateColor")
        self.put(n.inputs[0], c)
        return n.outputs[0], n.outputs[1], n.outputs[2]

    def vm(self, op, a, b=None):
        n = self.node("ShaderNodeVectorMath", operation=op)
        self.put(n.inputs[0], a)
        if b is not None:
            self.put(n.inputs[1], b)
        return n.outputs["Value"] if op in ("DOT_PRODUCT", "LENGTH", "DISTANCE") else n.outputs[0]

    # ------------------------------------------------------------ textures
    def image(self, im, vector=None, projection="FLAT", blend=0.25, extension="REPEAT", interpolation="Linear"):
        n = self.node("ShaderNodeTexImage", projection=projection, extension=extension, interpolation=interpolation)
        n.image = im
        if projection == "BOX":
            n.projection_blend = blend
        if vector is not None:
            self.nt.links.new(vector, n.inputs["Vector"])
        return n.outputs["Color"], n.outputs["Alpha"]
