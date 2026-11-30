bitforge-source 2
asset 100 library "Numbers"
graph 101 function "Answer"
  node 102 "entry"
    pin 103 exec-out "then" "" ""
    endpin
  endnode
  node 104 "return"
    pin 105 exec-in "in" "" ""
    endpin
    pin 106 data-in "value" "i32" "42"
    endpin
  endnode
  edge 103 105
endgraph
