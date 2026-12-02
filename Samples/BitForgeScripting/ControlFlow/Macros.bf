bitforge-source 4
asset 6000 library "Typed macros"
graph 6001 macro "Add offset"
  node 6002 "macro_entry"
    pin 6003 data-out "value" "i64" ""
    endpin
    pin 6004 data-out "offset" "i64" ""
      meta "default" "10"
    endpin
  endnode
  node 6005 "add"
    pin 6006 data-in "left" "i64" ""
    endpin
    pin 6007 data-in "right" "i64" ""
    endpin
    pin 6008 data-out "value" "i64" ""
    endpin
  endnode
  node 6009 "macro_exit"
    pin 6010 data-in "total" "i64" ""
    endpin
  endnode
  edge 6003 6006
  edge 6004 6007
  edge 6008 6010
endgraph
graph 6020 macro "Choose a path"
  node 6021 "macro_entry"
    pin 6022 exec-out "choose" "" ""
    endpin
    pin 6023 exec-out "skip" "" ""
    endpin
    pin 6024 data-out "condition" "bool" ""
    endpin
    pin 6025 data-out "amount" "i64" ""
    endpin
  endnode
  node 6026 "branch"
    pin 6027 exec-in "in" "" ""
    endpin
    pin 6028 data-in "condition" "bool" ""
    endpin
    pin 6029 exec-out "true" "" ""
    endpin
    pin 6030 exec-out "false" "" ""
    endpin
  endnode
  node 6031 "macro"
    meta "graph" "6001"
    pin 6032 data-in "value" "i64" ""
      meta "macro_port" "6003"
    endpin
    pin 6033 data-in "offset" "i64" ""
      meta "macro_port" "6004"
    endpin
    pin 6034 data-out "total" "i64" ""
      meta "macro_port" "6010"
    endpin
  endnode
  node 6035 "macro_exit"
    pin 6036 exec-in "accepted" "" ""
    endpin
    pin 6037 exec-in "declined" "" ""
    endpin
    pin 6038 data-in "total" "i64" ""
    endpin
  endnode
  edge 6022 6027
  edge 6023 6037
  edge 6024 6028
  edge 6025 6032
  edge 6029 6036
  edge 6030 6037
  edge 6034 6038
endgraph
