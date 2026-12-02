import unreal
cands = [
 "/Engine/EngineMaterials/WorldGridMaterial.WorldGridMaterial",
 "/Engine/EngineMaterials/DefaultMaterial.DefaultMaterial",
 "/Engine/EngineMaterials/DefaultDeferredDecalMaterial.DefaultDeferredDecalMaterial",
 "/Engine/EngineDebugMaterials/VertexColorMaterial.VertexColorMaterial",
 "/Engine/EngineMaterials/EditorBrushMaterial.EditorBrushMaterial",
]
for c in cands:
    a = unreal.EditorAssetLibrary.load_asset(c)
    unreal.log("[MatProbe] %s -> %s" % (c, a.get_name() if a else "NULL"))
