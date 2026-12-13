"""Export the saved MERIDIAN HATCHES CLOSED view layer for DOGFIGHT.
Run in a separate Blender 5.2 background instance. Never saves the source blend.
Output: one 36-byte position/normal/RGB vertex per triangle corner, segmented
by Blender object (future destruction parts remain independently addressable).
"""
import bpy, json, struct, math, os, array
from pathlib import Path
from mathutils import Vector

DEST = Path(r"D:\GROK\DOGFIGHT\assets\ships\meridian")
DEST.mkdir(parents=True, exist_ok=True)
scene=bpy.context.scene
layer=scene.view_layers.get("HATCHES CLOSED")
if layer is None: raise RuntimeError("HATCHES CLOSED view layer missing")
assert scene.unit_settings.scale_length == 1.0
depsgraph=bpy.context.evaluated_depsgraph_get()
asset=DEST/"meridian.shipmesh"
parts=[]
material_stats={}
vertex_count=0
# Sampling small temporary in-memory image copies avoids shipping 126 textures
# in the first geometry/waterline integration test; full PBR textures come later.
cache={}
def image_from_material(mat):
    if mat is None or not mat.use_nodes:return None
    for node in mat.node_tree.nodes:
        if node.type=="BSDF_PRINCIPLED":
            input=node.inputs.get("Base Color")
            if input:
                for link in input.links:
                    if link.from_node.type=="TEX_IMAGE" and link.from_node.image:
                        return link.from_node.image
    for node in mat.node_tree.nodes:
        if node.type=="TEX_IMAGE" and node.image and ("albedo" in node.image.name.lower() or "base" in node.image.name.lower()):
            return node.image
    return None
def choose_color(mat):
    if not mat:return (.47,.48,.48)
    rgba=tuple(mat.diffuse_color[:3])
    name=mat.name.casefold()
    # Material previews are sometimes left white even though node textures
    # define the final painted finish. Fallback only when no image is connected.
    if "antifoul" in name or "red" in name:return (.47,.13,.095)
    if "blue" in name or "boot" in name:return (.10,.27,.33)
    if "green" in name or "deck" in name:return (.17,.29,.24)
    if "hatch" in name:return (.30,.35,.38)
    if "glass" in name or "window" in name:return (.08,.15,.20)
    return tuple(max(.035,min(1.,float(v))) for v in rgba)
def sample_texture(mat,uv):
    if mat is None:return (.47,.48,.48)
    color=choose_color(mat)
    img=image_from_material(mat)
    if img is None or not img.has_data:return color
    key=img.name
    if key not in cache:
        try:
            # Work on in-memory image data in a throwaway Blender process.
            if img.size[0]>256 or img.size[1]>256:
                img.scale(256,256)
            w,h=map(int,img.size)
            pix=array.array('f',[0.0])*(w*h*4)
            img.pixels.foreach_get(pix)
            cache[key]=(w,h,pix)
        except Exception as ex:
            print("IMAGE_SAMPLE_FALLBACK",key,str(ex),flush=True)
            cache[key]=None
    d=cache[key]
    if not d:return color
    w,h,pix=d
    x=min(w-1,max(0,int((uv[0]%1.)*w)))
    y=min(h-1,max(0,int((uv[1]%1.)*h)))
    i=4*(y*w+x)
    # Blender returns scene-linear pixel values for colour textures.
    return tuple(max(.025,min(1.0,float(pix[i+k]))) for k in range(3))

with open(asset,"wb") as f:
    f.write(b"MERID001")
    f.write(struct.pack("<IIf",0,0,11.0)) # patched after export
    for obj in scene.objects:
        if obj.type!='MESH' or not obj.visible_get(view_layer=layer):
            continue
        eo=obj.evaluated_get(depsgraph)
        mesh=eo.to_mesh(preserve_all_data_layers=True,depsgraph=depsgraph)
        if not mesh: continue
        try:
            mesh.calc_loop_triangles()
            if not mesh.loop_triangles:continue
            start=vertex_count
            uv_layer=mesh.uv_layers.active
            normal_matrix=eo.matrix_world.to_3x3().inverted_safe().transposed()
            matlist=list(mesh.materials)
            for tri in mesh.loop_triangles:
                mat=matlist[tri.material_index] if tri.material_index<len(matlist) else None
                mname=mat.name if mat else "(none)"
                info=material_stats.setdefault(mname,{"triangles":0,"min_z":1e10,"max_z":-1e10})
                info["triangles"]+=1
                for vi,li in zip(tri.vertices,tri.loops):
                    world=eo.matrix_world @ mesh.vertices[vi].co
                    norm=(normal_matrix @ mesh.vertices[vi].normal).normalized()
                    uv=uv_layer.data[li].uv if uv_layer else (0.5,0.5)
                    rgb=sample_texture(mat,uv)
                    # Blender Z up, alongship X -> DOGFIGHT Y up, alongship Z.
                    f.write(struct.pack("<9f",world.y,world.z,world.x,
                                      norm.y,norm.z,norm.x,*rgb))
                    vertex_count+=1
                    info["min_z"]=min(info["min_z"],float(world.z))
                    info["max_z"]=max(info["max_z"],float(world.z))
            if vertex_count!=start:
                parts.append({"name":obj.name,"first_vertex":start,"vertices":vertex_count-start,
                              "materials":[m.name for m in mesh.materials if m]})
        finally:
            eo.to_mesh_clear()
    f.seek(8)
    f.write(struct.pack("<IIf",len(parts),vertex_count,11.0))
    f.seek(0,os.SEEK_END)
    for part in parts:
        nm=part["name"].encode("utf-8")[:95]
        f.write(struct.pack("<96sII",nm,part["first_vertex"],part["vertices"]))
assert any(p["name"].startswith("HATCH_LID_") for p in parts),"No hatch lids included"
assert vertex_count>20000
report={"source":bpy.data.filepath,"view_layer":layer.name,"waterline_guess_blender_z_m":11.0,
        "count_parts":len(parts),"count_vertices":vertex_count,
        "count_hatch_lids":sum(p["name"].startswith("HATCH_LID_") for p in parts),
        "material_z_extents":material_stats,
        "parts":parts}
(DEST/"meridian.parts.json").write_text(json.dumps(report,indent=2),encoding="utf-8")
print("MERIDIAN_EXPORTED",json.dumps({"path":str(asset),"bytes":asset.stat().st_size,
      "parts":len(parts),"vertices":vertex_count,"lids":report["count_hatch_lids"],
      "materials":len(material_stats)}),flush=True)
for name,item in material_stats.items():
    print("MAT",name,item["triangles"],round(item["min_z"],2),round(item["max_z"],2),flush=True)
