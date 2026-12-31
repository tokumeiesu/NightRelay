# Traffic direction and lane estimates
- Overture connector/road geometry and documented access restrictions decide
  allowed headings. A supported one-way restriction selects its declared
  direction, including one-way opposite the digitized line. Unknown or
  conditional rules, partly restricted links, ambiguous geographic side and
  unsupported geometry don't spawn civilian NPCs.
- Two-way traffic follows distinct paths offset to the legal side relative to
  *its own* direction. Country/map-unit boundaries come from Natural Earth
  v5.1.2 Admin-0 Map Units (public domain), not broad country rectangles.
  Source: https://www.naturalearthdata.com/downloads/10m-cultural-vectors/10m-admin-0-details/10m-admin-0-map-units/
  Terms: https://www.naturalearthdata.com/about/terms-of-use/
  The coarse map-unit geometry is not intended to determine exact jurisdiction
  on borders or throughout changes to coastline/reclaimed land. No guessed
  side is used outside classified coverage; use approved road metadata if present.
- Lane offsets are conservative geometric estimates, not a measured lane map.
  No assumed turn permissions/signal timing or automatic player control is added.
- Native Mass and non-Mass readers require the versioned lane sidecar (refreshed
  automatically through the Overture vector worker without fetching buildings
  again). An undirected/older cache does not spawn cars while missing fresh roads.
- NPC-only Chaos control disables automatic brake-to-reverse and keeps a forward
  gear. Player-controlled shifting remains unchanged.
