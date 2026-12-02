bitforge-source 4
asset 6400 library "Generic macros and functions"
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
graph 6480 function "Identity"
  meta "constraint.T" "numeric"
  node 6481 "entry"
    pin 6482 exec-out "then" "" ""
    endpin
    pin 6483 data-out "value" "$T" ""
      meta "index" "0"
    endpin
  endnode
  node 6484 "return"
    pin 6485 exec-in "in" "" ""
    endpin
    pin 6486 data-in "value" "$T" ""
    endpin
  endnode
  edge 6482 6485
  edge 6483 6486
endgraph
graph 6490 function "Identity i32"
  node 6491 "entry"
    pin 6492 exec-out "then" "" ""
    endpin
    pin 6493 data-out "value" "i32" ""
      meta "index" "0"
    endpin
  endnode
  node 6494 "call"
    meta "graph" "6480"
    meta "result" "6498"
    pin 6495 exec-in "in" "" ""
    endpin
    pin 6496 exec-out "then" "" ""
    endpin
    pin 6497 data-in "arg0" "?" ""
    endpin
  endnode
  node 6498 "local"
    pin 6499 data-in "initial" "?" ""
    endpin
    pin 6500 data-out "value" "?" ""
    endpin
  endnode
  node 6501 "return"
    pin 6502 exec-in "in" "" ""
    endpin
    pin 6503 data-in "value" "i32" ""
    endpin
  endnode
  edge 6492 6495
  edge 6493 6497
  edge 6496 6502
  edge 6500 6503
endgraph
graph 6510 function "Identity f64"
  node 6511 "entry"
    pin 6512 exec-out "then" "" ""
    endpin
    pin 6513 data-out "value" "f64" ""
      meta "index" "0"
    endpin
  endnode
  node 6514 "call"
    meta "graph" "6480"
    meta "result" "6518"
    pin 6515 exec-in "in" "" ""
    endpin
    pin 6516 exec-out "then" "" ""
    endpin
    pin 6517 data-in "arg0" "?" ""
    endpin
  endnode
  node 6518 "local"
    pin 6519 data-in "initial" "?" ""
    endpin
    pin 6520 data-out "value" "?" ""
    endpin
  endnode
  node 6521 "return"
    pin 6522 exec-in "in" "" ""
    endpin
    pin 6523 data-in "value" "f64" ""
    endpin
  endnode
  edge 6512 6515
  edge 6513 6517
  edge 6516 6522
  edge 6520 6523
endgraph
graph 6550 macro "Identity through a macro"
  meta "constraint.Value" "numeric"
  node 6551 "macro_entry"
    pin 6552 exec-out "then" "" ""
    endpin
    pin 6553 data-out "value" "$Value" ""
    endpin
  endnode
  node 6554 "call"
    meta "graph" "6480"
    meta "result" "6558"
    pin 6555 exec-in "in" "" ""
    endpin
    pin 6556 exec-out "then" "" ""
    endpin
    pin 6557 data-in "arg0" "?" ""
    endpin
  endnode
  node 6558 "local"
    pin 6559 data-in "initial" "?" ""
    endpin
    pin 6560 data-out "value" "?" ""
    endpin
  endnode
  node 6561 "macro_exit"
    pin 6562 exec-in "in" "" ""
    endpin
    pin 6563 data-in "value" "$Value" ""
    endpin
  endnode
  edge 6552 6555
  edge 6553 6557
  edge 6556 6562
  edge 6560 6563
endgraph
graph 6570 function "Identity through a macro i32"
  node 6571 "entry"
    pin 6572 exec-out "then" "" ""
    endpin
    pin 6573 data-out "value" "i32" ""
      meta "index" "0"
    endpin
  endnode
  node 6574 "macro"
    meta "graph" "6550"
    pin 6575 exec-in "in" "" ""
      meta "macro_port" "6552"
    endpin
    pin 6576 exec-out "then" "" ""
      meta "macro_port" "6562"
    endpin
    pin 6577 data-in "value" "?" ""
      meta "macro_port" "6553"
    endpin
    pin 6578 data-out "value" "?" ""
      meta "macro_port" "6563"
    endpin
  endnode
  node 6579 "return"
    pin 6580 exec-in "in" "" ""
    endpin
    pin 6581 data-in "value" "i32" ""
    endpin
  endnode
  edge 6572 6575
  edge 6573 6577
  edge 6576 6580
  edge 6578 6581
endgraph
