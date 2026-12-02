bitforge-source 4
asset 6400 library "Constrained macros"
graph 6401 macro "Double a number"
  meta "constraint.T" "numeric"
  node 6402 "macro_entry"
    pin 6403 data-out "value" "$T" ""
    endpin
  endnode
  node 6404 "add"
    pin 6405 data-in "left" "$T" ""
    endpin
    pin 6406 data-in "right" "$T" ""
    endpin
    pin 6407 data-out "value" "$T" ""
    endpin
  endnode
  node 6408 "macro_exit"
    pin 6409 data-in "total" "$T" ""
    endpin
  endnode
  edge 6403 6405
  edge 6403 6406
  edge 6407 6409
endgraph
graph 6420 macro "Double twice"
  meta "constraint.Number" "numeric"
  node 6421 "macro_entry"
    pin 6422 data-out "number" "$Number" ""
    endpin
  endnode
  node 6423 "macro"
    meta "graph" "6401"
    pin 6424 data-in "value" "?" ""
      meta "macro_port" "6403"
    endpin
    pin 6425 data-out "total" "?" ""
      meta "macro_port" "6409"
    endpin
  endnode
  node 6426 "macro"
    meta "graph" "6401"
    pin 6427 data-in "value" "?" ""
      meta "macro_port" "6403"
    endpin
    pin 6428 data-out "total" "?" ""
      meta "macro_port" "6409"
    endpin
  endnode
  node 6429 "macro_exit"
    pin 6430 data-in "total" "$Number" ""
    endpin
  endnode
  edge 6422 6424
  edge 6425 6427
  edge 6428 6430
endgraph
graph 6450 function "Multiply i32 by four"
  node 6451 "entry"
    pin 6452 exec-out "then" "" ""
    endpin
    pin 6453 data-out "number" "i32" ""
      meta "index" "0"
    endpin
  endnode
  node 6454 "macro"
    meta "graph" "6420"
    pin 6455 data-in "number" "?" ""
      meta "macro_port" "6422"
    endpin
    pin 6456 data-out "total" "?" ""
      meta "macro_port" "6430"
    endpin
  endnode
  node 6457 "return"
    pin 6458 exec-in "in" "" ""
    endpin
    pin 6459 data-in "value" "i32" ""
    endpin
  endnode
  edge 6452 6458
  edge 6453 6455
  edge 6456 6459
endgraph
graph 6470 function "Multiply f64 by four"
  node 6471 "entry"
    pin 6472 exec-out "then" "" ""
    endpin
    pin 6473 data-out "number" "f64" ""
      meta "index" "0"
    endpin
  endnode
  node 6474 "macro"
    meta "graph" "6420"
    pin 6475 data-in "number" "?" ""
      meta "macro_port" "6422"
    endpin
    pin 6476 data-out "total" "?" ""
      meta "macro_port" "6430"
    endpin
  endnode
  node 6477 "return"
    pin 6478 exec-in "in" "" ""
    endpin
    pin 6479 data-in "value" "f64" ""
    endpin
  endnode
  edge 6472 6478
  edge 6473 6475
  edge 6476 6479
endgraph
