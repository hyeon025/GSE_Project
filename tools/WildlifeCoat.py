"""Bake a small fur palette into the mesh for the game's texture-free renderer."""
from math import sin


def shade_coat(obj, swatches, grain):
    mesh = obj.data
    accum = [0.0] * len(mesh.vertices)
    counts = [0] * len(mesh.vertices)
    polygons = list(mesh.polygons)
    def luminance(color):
        return (color[0] * .30 + color[1] * .59 + color[2] * .11) ** .5
    for face in polygons:
        value = luminance(mesh.materials[face.material_index].diffuse_color)
        for index in face.vertices:
            accum[index] += value
            counts[index] += 1
    values = [value / max(1, n) for value, n in zip(accum, counts)]
    levels = [luminance(mat.diffuse_color) for mat in swatches]
    mesh.materials.clear()
    for mat in swatches:
        mesh.materials.append(mat)
    for face in polygons:
        x, y, z = face.center
        # Broad changes along the flank, with narrower broken streaks in the brush.
        variation = .64 * sin(37*x + 10*y + 6*z) + .36 * sin(74*x - 16*y + 13*z)
        mean = sum(values[i] for i in face.vertices) / len(face.vertices)
        value = mean + grain * variation
        face.material_index = min(range(len(levels)), key=lambda i: abs(levels[i] - value))
