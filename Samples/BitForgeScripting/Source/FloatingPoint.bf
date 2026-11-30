bitforge-source 2
asset 500 library "Floating point"
graph 501 function "Add constants"
  node 502 "entry"
    pin 503 exec-out "then" "" ""
    endpin
  endnode
  node 504 "add"
    pin 507 data-in "left" "f32" "1.5"
    endpin
    pin 508 data-in "right" "f32" "2.0"
    endpin
    pin 509 data-out "value" "f32" ""
    endpin
  endnode
  node 510 "return"
    pin 511 exec-in "in" "" ""
    endpin
    pin 512 data-in "value" "f32" ""
    endpin
  endnode
  edge 503 511
  edge 509 512
endgraph
graph 520 function "Less than"
  node 521 "entry"
    pin 522 exec-out "then" "" ""
    endpin
    pin 523 data-out "left" "f32" ""
      meta "index" "0"
    endpin
    pin 524 data-out "right" "f32" ""
      meta "index" "1"
    endpin
  endnode
  node 525 "less"
    pin 528 data-in "left" "f32" ""
    endpin
    pin 529 data-in "right" "f32" ""
    endpin
    pin 530 data-out "value" "bool" ""
    endpin
  endnode
  node 531 "return"
    pin 532 exec-in "in" "" ""
    endpin
    pin 533 data-in "value" "bool" ""
    endpin
  endnode
  edge 523 528
  edge 524 529
  edge 522 532
  edge 530 533
endgraph
graph 540 function "Scale by two"
  node 541 "entry"
    pin 542 exec-out "then" "" ""
    endpin
    pin 543 data-out "value" "f32" ""
      meta "index" "0"
    endpin
  endnode
  node 544 "multiply"
    pin 547 data-in "left" "f32" ""
    endpin
    pin 548 data-in "right" "f32" "2.0"
    endpin
    pin 549 data-out "value" "f32" ""
    endpin
  endnode
  node 550 "return"
    pin 551 exec-in "in" "" ""
    endpin
    pin 552 data-in "value" "f32" ""
    endpin
  endnode
  edge 542 551
  edge 543 547
  edge 549 552
endgraph
graph 560 function "Divide"
  node 561 "entry"
    pin 562 exec-out "then" "" ""
    endpin
    pin 563 data-out "numerator" "f32" ""
      meta "index" "0"
    endpin
    pin 564 data-out "denominator" "f32" ""
      meta "index" "1"
    endpin
  endnode
  node 565 "divide"
    pin 568 data-in "left" "f32" ""
    endpin
    pin 569 data-in "right" "f32" ""
    endpin
    pin 570 data-out "value" "f32" ""
    endpin
  endnode
  node 571 "return"
    pin 572 exec-in "in" "" ""
    endpin
    pin 573 data-in "value" "f32" ""
    endpin
  endnode
  edge 562 572
  edge 563 568
  edge 564 569
  edge 570 573
endgraph
graph 580 function "Call scale by two"
  node 581 "entry"
    pin 582 exec-out "then" "" ""
    endpin
    pin 583 data-out "value" "f32" ""
      meta "index" "0"
    endpin
  endnode
  node 584 "local"
    pin 585 data-in "initial" "f32" "0"
    endpin
    pin 586 data-out "value" "f32" ""
    endpin
  endnode
  node 587 "call"
    meta "graph" "540"
    meta "result" "584"
    pin 588 exec-in "in" "" ""
    endpin
    pin 589 data-in "arg0" "f32" ""
    endpin
    pin 590 exec-out "then" "" ""
    endpin
  endnode
  node 591 "return"
    pin 592 exec-in "in" "" ""
    endpin
    pin 593 data-in "value" "f32" ""
    endpin
  endnode
  edge 582 588
  edge 583 589
  edge 586 593
  edge 590 592
endgraph
