bitforge-source 2
asset 777002 library "Packaged asset"
graph 777003 function "Asset value"
  node 777004 "entry"
    pin 777005 exec-out "then" "" ""
  endnode
  node 777006 "return"
    pin 777007 exec-in "in" "" ""
    pin 777008 data-in "value" "i32" "42"
  endnode
  edge 777005 777007
endgraph
