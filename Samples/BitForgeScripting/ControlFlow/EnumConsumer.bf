bitforge-source 2
asset 4900 library "Cross-asset enum call"
graph 4901 function "Forward default state"
  node 4902 "entry"
    pin 4903 exec-out "then" "" ""
    endpin
  endnode
  node 4904 "local"
    pin 4905 data-in "initial" "enum:4890" ""
    endpin
    pin 4906 data-out "value" "enum:4890" ""
    endpin
  endnode
  node 4907 "call"
    meta "asset" "4800"
    meta "graph" "4801"
    meta "result" "4904"
    pin 4908 exec-in "in" "" ""
    endpin
    pin 4909 exec-out "then" "" ""
    endpin
  endnode
  node 4910 "return"
    pin 4911 exec-in "in" "" ""
    endpin
    pin 4912 data-in "value" "enum:4890" ""
    endpin
  endnode
  edge 4903 4908
  edge 4906 4912
  edge 4909 4911
endgraph
