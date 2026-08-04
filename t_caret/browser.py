"""Dependency-free Tk renderer for T_Caret documents, including animated 3D cubes."""

from __future__ import annotations

import math
import time
import tkinter as tk
from dataclasses import dataclass

from .document import Color, Document, Element, Mesh3D, Vec3
from .script import Runtime


def _hex(color: Color, shade: float = 1.0) -> str:
    channels = [max(0, min(255, round(value * shade * 255))) for value in (color.red, color.green, color.blue)]
    return "#" + "".join(f"{value:02x}" for value in channels)


def _sub(a: Vec3, b: Vec3) -> Vec3: return Vec3(a.x - b.x, a.y - b.y, a.z - b.z)
def _dot(a: Vec3, b: Vec3) -> float: return a.x * b.x + a.y * b.y + a.z * b.z
def _cross(a: Vec3, b: Vec3) -> Vec3: return Vec3(a.y*b.z-a.z*b.y, a.z*b.x-a.x*b.z, a.x*b.y-a.y*b.x)
def _unit(v: Vec3) -> Vec3:
    length = math.sqrt(_dot(v, v)) or 1
    return Vec3(v.x / length, v.y / length, v.z / length)


def _rotate(point: Vec3, angles: Vec3) -> Vec3:
    x, y, z = point.x, point.y, point.z
    ax, ay, az = (math.radians(value) for value in (angles.x, angles.y, angles.z))
    c, s = math.cos(ax), math.sin(ax); y, z = y*c-z*s, y*s+z*c
    c, s = math.cos(ay), math.sin(ay); x, z = x*c+z*s, -x*s+z*c
    c, s = math.cos(az), math.sin(az); x, y = x*c-y*s, x*s+y*c
    return Vec3(x, y, z)


@dataclass(slots=True)
class _ProjectedFace:
    depth: float
    points: list[float]
    color: str


class Browser:
    def __init__(self, document: Document, visible: bool = True):
        self.document = document
        self.runtime = Runtime(document.script)
        self.root = tk.Tk()
        self.root.title(document.title)
        self.root.resizable(False, False)
        self.canvas = tk.Canvas(self.root, width=document.viewport_width, height=document.viewport_height,
                                highlightthickness=0, background=_hex(document.background))
        self.canvas.pack()
        if not visible: self.root.withdraw()
        self.start = time.perf_counter()
        self.closed = False
        self.root.protocol("WM_DELETE_WINDOW", self._close)

    def _close(self) -> None:
        self.closed = True
        self.root.destroy()

    def _project(self, point: Vec3) -> tuple[float, float, float] | None:
        scene = self.document.scene3d
        forward = _unit(_sub(scene.target, scene.camera))
        right = _unit(_cross(forward, Vec3(0, 1, 0)))
        up = _cross(right, forward)
        relative = _sub(point, scene.camera)
        x, y, depth = _dot(relative, right), _dot(relative, up), _dot(relative, forward)
        if depth <= .05: return None
        scale = (self.document.viewport_height * .5) / math.tan(math.radians(scene.field_of_view_degrees) * .5)
        return self.document.viewport_width * .5 + x * scale / depth, self.document.viewport_height * .5 - y * scale / depth, depth

    def _cube_faces(self, mesh: Mesh3D, elapsed: float) -> list[_ProjectedFace]:
        vertices: list[tuple[float, float, float] | None] = []
        angle = Vec3(mesh.rotation_degrees.x + mesh.spin_degrees_per_second.x * elapsed,
                     mesh.rotation_degrees.y + mesh.spin_degrees_per_second.y * elapsed,
                     mesh.rotation_degrees.z + mesh.spin_degrees_per_second.z * elapsed)
        for index in range(8):
            point = Vec3((.5 if index & 1 else -.5) * mesh.scale.x,
                         (.5 if index & 2 else -.5) * mesh.scale.y,
                         (.5 if index & 4 else -.5) * mesh.scale.z)
            point = _rotate(point, angle)
            point = Vec3(point.x + mesh.position.x, point.y + mesh.position.y, point.z + mesh.position.z)
            vertices.append(self._project(point))
        faces = ((0,1,3,2),(4,6,7,5),(0,4,5,1),(2,3,7,6),(0,2,6,4),(1,5,7,3))
        result: list[_ProjectedFace] = []
        for face_index, indices in enumerate(faces):
            projected = [vertices[index] for index in indices]
            if any(point is None for point in projected): continue
            points = [coordinate for point in projected for coordinate in point[:2]]
            result.append(_ProjectedFace(sum(point[2] for point in projected) / 4, points, _hex(mesh.color, .65 + face_index * .055)))
        return result

    def _draw_3d(self) -> None:
        if not self.document.scene3d: return
        faces = [face for cube in self.document.scene3d.cubes for face in self._cube_faces(cube, time.perf_counter() - self.start)]
        for face in sorted(faces, key=lambda item: item.depth, reverse=True):
            self.canvas.create_polygon(*face.points, fill=face.color, outline=_hex(Color(1, 1, 1)), width=1)

    def _font(self, element: Element) -> tuple[str, int, str]:
        declared = next((font for font in self.document.fonts if font.name == element.font), None)
        family = declared.family if declared and declared.family else "Segoe UI"
        styles = []
        if declared and declared.weight >= 600: styles.append("bold")
        if declared and declared.italic: styles.append("italic")
        return family, max(1, round(element.font_size)), " ".join(styles)

    def _draw_element(self, element: Element, parent_x: float, parent_y: float) -> None:
        x, y = parent_x + element.bounds.x, parent_y + element.bounds.y
        if element.kind == "panel":
            self.canvas.create_rectangle(x, y, x + element.bounds.width, y + element.bounds.height,
                                         fill=_hex(element.background), outline="")
            for child in element.children: self._draw_element(child, x, y)
        elif element.kind == "text":
            self.canvas.create_text(x, y, anchor="nw", text=self.runtime.interpolate(element.content),
                                    fill=_hex(element.foreground), font=self._font(element))
        else:
            tag = f"button_{id(element)}"
            self.canvas.create_rectangle(x, y, x + element.bounds.width, y + element.bounds.height,
                                         fill=_hex(element.background), outline="", tags=(tag,))
            self.canvas.create_text(x + element.bounds.width / 2, y + element.bounds.height / 2,
                                    text=self.runtime.interpolate(element.content), fill=_hex(element.foreground),
                                    font=self._font(element), tags=(tag,))
            if element.on_click:
                def clicked(_event, action=element.on_click):
                    self.runtime.invoke(action); self.render()
                self.canvas.tag_bind(tag, "<ButtonRelease-1>", clicked)

    def render(self) -> None:
        self.canvas.delete("all")
        self.canvas.configure(background=_hex(self.document.background))
        self._draw_3d()
        for element in self.document.elements: self._draw_element(element, 0, 0)

    def run(self, frame_limit: int = 0) -> None:
        frames = 0
        try:
            while not self.closed:
                self.render(); self.root.update_idletasks(); self.root.update(); frames += 1
                if frame_limit and frames >= frame_limit: break
                time.sleep(1 / 60)
        except tk.TclError:
            pass
        finally:
            if not self.closed:
                self.closed = True; self.root.destroy()


def run(document: Document, *, visible: bool = True, frame_limit: int = 0) -> None:
    Browser(document, visible).run(frame_limit)
