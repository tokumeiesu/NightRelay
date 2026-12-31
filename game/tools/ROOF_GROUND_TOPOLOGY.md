# Roof classification and ground-connected visual review (0.3.130)

In a height-unverified camera mesh a dark/colored image seam is not a wall or an automatic pitch transition. Match elevated source RGB triangles to a unique mapped building outline and an independently registered ground surface; ground-like triangles belong to the terrain layer. Component and area support are required. Classify the roof's internal shared edges from adjacent face normals and relative slope as ridges, valleys or other pitch changes. Aerial and satellite lines may support an edge at suitable native resolution; a painted or shaded boundary alone does not change height.

Only the real perimeter of a connected roof component may be connected toward ground. Original visible facade pixels take priority; estimated closure is a separate visual-only type with building-derived colors, never a measured wall claim. Unreal rechecks live ground for every base endpoint. A historic global visual offset is not applied. A withheld fragment is not a completed building. Measured and existing separately labelled single-photo routes are not overridden.

Terminology source: https://www.mlit.go.jp/plateaudocument02/tocC/tocC_03/tocC_03_01/tocC_03_01_03/

