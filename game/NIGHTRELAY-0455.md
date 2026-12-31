# Night Relay 0.3.455 — 橋台接続0cmフラッシュ化 & flatBankDatum 共通関数化

1. `NRRoadEarthwork.inl`: 橋台外（`OutAlong > 0`）の天井オフセットを `-56cm` → `0cm` へ是正し、橋の内側 `320cm` にかけて滑らかに `-56cm` へ落とすことで、地上道路と橋床版が段差 0cm で接続するよう統一。
2. `NRRoadEarthwork.inl`: 河川基準クランプを `NRRiver::flatBankDatum()` の単一共通関数呼び出しへ統合。
