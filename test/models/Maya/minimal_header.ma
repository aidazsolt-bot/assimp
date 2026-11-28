//Maya ASCII 2009 scene
//Name: minimal_header.ma
//Last modified: Sat, Nov 28, 2026 00:00:00 AM
requires maya "2009";
currentUnit -l centimeter -a degree -t film;
fileInfo "application" "maya";
fileInfo "product" "Maya Unlimited 2009";
fileInfo "version" "2009";
createNode transform -n "Models";
createNode transform -n "Piece" -p "Models";
createNode mesh -n "PieceShape" -p "Piece";
	setAttr -s 3 ".vt";
	setAttr ".vt[0:2]"  0 0 0 1 0 0 0 1 0;
	setAttr -s 3 ".ed";
	setAttr ".ed[0:2]"  0 1 0 1 2 0 2 0 0;
	setAttr -s 3 ".uvst[0].uvsp[0:2]" -type "float2" 0 0 1 0 0 1 ;
	setAttr -s 1 ".fc";
	setAttr ".fc[0:0]" -type "polyFaces" 
		f 3 0 1 2
		mu 0 3 0 1 2
		;
createNode transform -n "Cap" -p "Models";
createNode mesh -n "CapShape" -p "Cap";
	setAttr -s 3 ".vt";
	setAttr ".vt[0:2]"  0 0 1 1 0 1 0 1 1;
	setAttr -s 3 ".ed";
	setAttr ".ed[0:2]"  0 1 0 1 2 0 2 0 0;
	setAttr -s 1 ".fc";
	setAttr ".fc[0:0]" -type "polyFaces" 
		f 3 0 1 2
		;
createNode lambert -n "lambert1";
	setAttr ".c" -type "float3" 1 0.2 0.1 ;
	setAttr ".ambc" -type "float3" 0.1 0.05 0.02 ;
	setAttr ".it" -type "float3" 0 0.01 0 ;
	setAttr ".tr" -type "float3" 0 0 0 ;
createNode shadingEngine -n "lambert1SG";
	setAttr ".ihi" 0;
	setAttr ".ro" yes;
createNode phong -n "phong1";
	setAttr ".c" -type "float3" 0.2 0.4 0.9 ;
	setAttr ".sc" -type "float3" 0.8 0.8 0.8 ;
	setAttr ".cp" 20;
	setAttr ".rfl" 0.35;
createNode shadingEngine -n "phong1SG";
	setAttr ".ihi" 0;
	setAttr ".ro" yes;
connectAttr "lambert1.oc" "lambert1SG.ss";
connectAttr "PieceShape.iog" "lambert1SG.dsm" -na;
connectAttr "phong1.oc" "phong1SG.ss";
connectAttr "CapShape.iog" "phong1SG.dsm" -na;
