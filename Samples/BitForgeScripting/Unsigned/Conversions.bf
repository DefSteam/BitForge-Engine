bitforge-source 2
asset 1000 library "Numeric conversions"
graph 1001 function "i32 to u32"
  node 1002 "entry"
    pin 1003 exec-out "then" "" ""
    endpin
    pin 1004 data-out "number" "i32" ""
      meta "index" "0"
    endpin
  endnode
  node 1005 "convert"
    pin 1006 data-in "input" "i32" ""
    endpin
    pin 1007 data-out "value" "u32" ""
    endpin
  endnode
  node 1008 "return"
    pin 1009 exec-in "in" "" ""
    endpin
    pin 1010 data-in "value" "u32" ""
    endpin
  endnode
  edge 1003 1009
  edge 1004 1006
  edge 1007 1010
endgraph
graph 1021 function "u32 to i32"
  node 1022 "entry"
    pin 1023 exec-out "then" "" ""
    endpin
    pin 1024 data-out "number" "u32" ""
      meta "index" "0"
    endpin
  endnode
  node 1025 "convert"
    pin 1026 data-in "input" "u32" ""
    endpin
    pin 1027 data-out "value" "i32" ""
    endpin
  endnode
  node 1028 "return"
    pin 1029 exec-in "in" "" ""
    endpin
    pin 1030 data-in "value" "i32" ""
    endpin
  endnode
  edge 1023 1029
  edge 1024 1026
  edge 1027 1030
endgraph
graph 1041 function "i32 to f32"
  node 1042 "entry"
    pin 1043 exec-out "then" "" ""
    endpin
    pin 1044 data-out "number" "i32" ""
      meta "index" "0"
    endpin
  endnode
  node 1045 "convert"
    pin 1046 data-in "input" "i32" ""
    endpin
    pin 1047 data-out "value" "f32" ""
    endpin
  endnode
  node 1048 "return"
    pin 1049 exec-in "in" "" ""
    endpin
    pin 1050 data-in "value" "f32" ""
    endpin
  endnode
  edge 1043 1049
  edge 1044 1046
  edge 1047 1050
endgraph
graph 1061 function "u32 to f32"
  node 1062 "entry"
    pin 1063 exec-out "then" "" ""
    endpin
    pin 1064 data-out "number" "u32" ""
      meta "index" "0"
    endpin
  endnode
  node 1065 "convert"
    pin 1066 data-in "input" "u32" ""
    endpin
    pin 1067 data-out "value" "f32" ""
    endpin
  endnode
  node 1068 "return"
    pin 1069 exec-in "in" "" ""
    endpin
    pin 1070 data-in "value" "f32" ""
    endpin
  endnode
  edge 1063 1069
  edge 1064 1066
  edge 1067 1070
endgraph
graph 1081 function "f32 to i32"
  node 1082 "entry"
    pin 1083 exec-out "then" "" ""
    endpin
    pin 1084 data-out "number" "f32" ""
      meta "index" "0"
    endpin
  endnode
  node 1085 "convert"
    pin 1086 data-in "input" "f32" ""
    endpin
    pin 1087 data-out "value" "i32" ""
    endpin
  endnode
  node 1088 "return"
    pin 1089 exec-in "in" "" ""
    endpin
    pin 1090 data-in "value" "i32" ""
    endpin
  endnode
  edge 1083 1089
  edge 1084 1086
  edge 1087 1090
endgraph
graph 1101 function "f32 to u32"
  node 1102 "entry"
    pin 1103 exec-out "then" "" ""
    endpin
    pin 1104 data-out "number" "f32" ""
      meta "index" "0"
    endpin
  endnode
  node 1105 "convert"
    pin 1106 data-in "input" "f32" ""
    endpin
    pin 1107 data-out "value" "u32" ""
    endpin
  endnode
  node 1108 "return"
    pin 1109 exec-in "in" "" ""
    endpin
    pin 1110 data-in "value" "u32" ""
    endpin
  endnode
  edge 1103 1109
  edge 1104 1106
  edge 1107 1110
endgraph
