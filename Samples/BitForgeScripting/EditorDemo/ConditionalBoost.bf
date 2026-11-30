bitforge-source 2
asset 400 class "Conditional Speed Boost"
graph 301 event "BoostActor"
  node 302 "entry"
    pin 303 exec-out "then" "" ""
    endpin
  endnode
  node 304 "native"
    meta "member" "1159628644098354033"
    meta "type" "15242933076416261847"
    pin 305 exec-in "in" "" ""
    endpin
    pin 306 exec-out "then" "" ""
    endpin
  endnode
  node 307 "return"
    pin 308 exec-in "in" "" ""
    endpin
  endnode
  node 310 "branch"
    pin 311 exec-in "in" "" ""
    endpin
    pin 312 data-in "condition" "bool" "true"
    endpin
    pin 313 exec-out "true" "" ""
    endpin
    pin 314 exec-out "false" "" ""
    endpin
  endnode
  edge 303 311
  edge 306 308
  edge 313 305
  edge 314 308
endgraph
