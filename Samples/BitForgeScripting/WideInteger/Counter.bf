bitforge-source 2
asset 2600 class "Wide integer counter"
member 2650 variable "count" "u64" "18446744073709551615"
endmember
member 2651 variable "signed_count" "i64" "-9223372036854775808"
endmember
graph 2601 event "Copy unsigned count"
  node 2602 "entry"
    pin 2603 exec-out "then" "" ""
    endpin
  endnode
  node 2604 "local"
    pin 2605 data-in "initial" "u64" "0"
    endpin
    pin 2606 data-out "value" "u64" ""
    endpin
  endnode
  node 2607 "member_get"
    meta "member" "2650"
    meta "result" "2604"
    pin 2608 exec-in "in" "" ""
    endpin
    pin 2609 exec-out "then" "" ""
    endpin
  endnode
  node 2610 "member_set"
    meta "member" "2650"
    pin 2611 exec-in "in" "" ""
    endpin
    pin 2612 data-in "arg0" "u64" ""
    endpin
    pin 2613 exec-out "then" "" ""
    endpin
  endnode
  node 2614 "return"
    pin 2615 exec-in "in" "" ""
    endpin
  endnode
  edge 2603 2608
  edge 2606 2612
  edge 2609 2611
  edge 2613 2615
endgraph
graph 2621 event "Copy signed count"
  node 2622 "entry"
    pin 2623 exec-out "then" "" ""
    endpin
  endnode
  node 2624 "local"
    pin 2625 data-in "initial" "i64" "0"
    endpin
    pin 2626 data-out "value" "i64" ""
    endpin
  endnode
  node 2627 "member_get"
    meta "member" "2651"
    meta "result" "2624"
    pin 2628 exec-in "in" "" ""
    endpin
    pin 2629 exec-out "then" "" ""
    endpin
  endnode
  node 2630 "member_set"
    meta "member" "2651"
    pin 2631 exec-in "in" "" ""
    endpin
    pin 2632 data-in "arg0" "i64" ""
    endpin
    pin 2633 exec-out "then" "" ""
    endpin
  endnode
  node 2634 "return"
    pin 2635 exec-in "in" "" ""
    endpin
  endnode
  edge 2623 2628
  edge 2626 2632
  edge 2629 2631
  edge 2633 2635
endgraph
