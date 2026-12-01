bitforge-source 2
asset 3000 library "Lossless numeric widening"
graph 3001 function "i32 to i64"
  node 3002 "entry"
    pin 3003 exec-out "then" "" ""
    endpin
    pin 3004 data-out "input" "i32" ""
      meta "index" "0"
    endpin
  endnode
  node 3005 "return"
    pin 3006 exec-in "in" "" ""
    endpin
    pin 3007 data-in "value" "i64" ""
    endpin
  endnode
  edge 3003 3006
  edge 3004 3007
endgraph
graph 3021 function "i32 to f64"
  node 3022 "entry"
    pin 3023 exec-out "then" "" ""
    endpin
    pin 3024 data-out "input" "i32" ""
      meta "index" "0"
    endpin
  endnode
  node 3025 "return"
    pin 3026 exec-in "in" "" ""
    endpin
    pin 3027 data-in "value" "f64" ""
    endpin
  endnode
  edge 3023 3026
  edge 3024 3027
endgraph
graph 3041 function "u32 to i64"
  node 3042 "entry"
    pin 3043 exec-out "then" "" ""
    endpin
    pin 3044 data-out "input" "u32" ""
      meta "index" "0"
    endpin
  endnode
  node 3045 "return"
    pin 3046 exec-in "in" "" ""
    endpin
    pin 3047 data-in "value" "i64" ""
    endpin
  endnode
  edge 3043 3046
  edge 3044 3047
endgraph
graph 3061 function "u32 to u64"
  node 3062 "entry"
    pin 3063 exec-out "then" "" ""
    endpin
    pin 3064 data-out "input" "u32" ""
      meta "index" "0"
    endpin
  endnode
  node 3065 "return"
    pin 3066 exec-in "in" "" ""
    endpin
    pin 3067 data-in "value" "u64" ""
    endpin
  endnode
  edge 3063 3066
  edge 3064 3067
endgraph
graph 3081 function "u32 to f64"
  node 3082 "entry"
    pin 3083 exec-out "then" "" ""
    endpin
    pin 3084 data-out "input" "u32" ""
      meta "index" "0"
    endpin
  endnode
  node 3085 "return"
    pin 3086 exec-in "in" "" ""
    endpin
    pin 3087 data-in "value" "f64" ""
    endpin
  endnode
  edge 3083 3086
  edge 3084 3087
endgraph
graph 3101 function "f32 to f64"
  node 3102 "entry"
    pin 3103 exec-out "then" "" ""
    endpin
    pin 3104 data-out "input" "f32" ""
      meta "index" "0"
    endpin
  endnode
  node 3105 "return"
    pin 3106 exec-in "in" "" ""
    endpin
    pin 3107 data-in "value" "f64" ""
    endpin
  endnode
  edge 3103 3106
  edge 3104 3107
endgraph
graph 3121 function "Take two wide arguments"
  node 3122 "entry"
    pin 3123 exec-out "then" "" ""
    endpin
    pin 3124 data-out "signed" "i64" ""
      meta "index" "0"
    endpin
    pin 3125 data-out "unsigned" "u64" ""
      meta "index" "1"
    endpin
  endnode
  node 3126 "return"
    pin 3127 exec-in "in" "" ""
    endpin
    pin 3128 data-in "value" "i64" ""
    endpin
  endnode
  edge 3123 3127
  edge 3124 3128
endgraph
graph 3141 function "Widen one value for two arguments"
  node 3142 "entry"
    pin 3143 exec-out "then" "" ""
    endpin
  endnode
  node 3144 "local"
    pin 3145 data-in "initial" "u32" "4294967295"
    endpin
    pin 3146 data-out "value" "u32" ""
    endpin
  endnode
  node 3147 "local"
    pin 3148 data-in "initial" "i64" "0"
    endpin
    pin 3149 data-out "value" "i64" ""
    endpin
  endnode
  node 3150 "call"
    meta "graph" "3121"
    meta "result" "3147"
    pin 3151 exec-in "in" "" ""
    endpin
    pin 3152 exec-out "then" "" ""
    endpin
    pin 3153 data-in "arg0" "i64" ""
    endpin
    pin 3154 data-in "arg1" "u64" ""
    endpin
  endnode
  node 3155 "return"
    pin 3156 exec-in "in" "" ""
    endpin
    pin 3157 data-in "value" "i64" ""
    endpin
  endnode
  edge 3143 3151
  edge 3146 3153
  edge 3146 3154
  edge 3149 3157
  edge 3152 3156
endgraph
