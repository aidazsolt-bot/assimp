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
	setAttr -s 1 ".fc";
	setAttr ".fc[0:0]" -type "polyFaces" 
		f 3 0 1 2
		;
