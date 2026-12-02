bitforge-source 4
asset 6200 library "Use typed macros"
graph 6201 function "Choose an amount"
  node 6202 "entry"
    pin 6203 exec-out "then" "" ""
    endpin
    pin 6204 data-out "choose" "bool" ""
      meta "index" "0"
    endpin
    pin 6205 data-out "accept" "bool" ""
      meta "index" "1"
    endpin
    pin 6206 data-out "amount" "i64" ""
      meta "index" "2"
    endpin
  endnode
  node 6207 "branch"
    pin 6208 exec-in "in" "" ""
    endpin
    pin 6209 data-in "condition" "bool" ""
    endpin
    pin 6210 exec-out "true" "" ""
    endpin
    pin 6211 exec-out "false" "" ""
    endpin
  endnode
  node 6212 "macro"
    meta "asset" "6000"
    meta "graph" "6020"
    pin 6213 exec-in "choose" "" ""
      meta "macro_port" "6022"
    endpin
    pin 6214 exec-in "skip" "" ""
      meta "macro_port" "6023"
    endpin
    pin 6215 data-in "condition" "bool" ""
      meta "macro_port" "6024"
    endpin
    pin 6216 data-in "amount" "i64" ""
      meta "macro_port" "6025"
    endpin
    pin 6217 exec-out "accepted" "" ""
      meta "macro_port" "6036"
    endpin
    pin 6218 exec-out "declined" "" ""
      meta "macro_port" "6037"
    endpin
    pin 6219 data-out "total" "i64" ""
      meta "macro_port" "6038"
    endpin
  endnode
  node 6220 "return"
    pin 6221 exec-in "in" "" ""
    endpin
    pin 6222 data-in "value" "i64" ""
    endpin
  endnode
  node 6223 "return"
    pin 6224 exec-in "in" "" ""
    endpin
    pin 6225 data-in "value" "i64" "-1"
    endpin
  endnode
  edge 6203 6208
  edge 6204 6209
  edge 6205 6215
  edge 6206 6216
  edge 6210 6213
  edge 6211 6214
  edge 6217 6221
  edge 6218 6224
  edge 6219 6222
endgraph
