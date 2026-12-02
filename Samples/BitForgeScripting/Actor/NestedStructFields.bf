bitforge-source 2
asset 5600 class "Persistent inventory slot"
member 5690 variable "slot" "struct:5292" ""
endmember
graph 5601 event "Populate empty slot"
  node 5602 "entry"
    pin 5603 exec-out "then" "" ""
    endpin
  endnode
  node 5604 "local"
    pin 5605 data-in "initial" "struct:5292" ""
    endpin
    pin 5606 data-out "value" "struct:5292" ""
    endpin
  endnode
  node 5607 "member_get"
    meta "member" "5690"
    meta "result" "5604"
    pin 5608 exec-in "in" "" ""
    endpin
    pin 5609 exec-out "then" "" ""
    endpin
  endnode
  node 5610 "struct_get"
    meta "field" "2"
    pin 5611 data-in "input" "struct:5290" ""
    endpin
    pin 5612 data-out "value" "i32" ""
    endpin
  endnode
  node 5613 "equal"
    pin 5614 data-in "left" "i32" ""
    endpin
    pin 5615 data-in "right" "i32" "0"
    endpin
    pin 5616 data-out "value" "bool" ""
    endpin
  endnode
  node 5617 "branch"
    pin 5618 exec-in "in" "" ""
    endpin
    pin 5619 data-in "condition" "bool" ""
    endpin
    pin 5620 exec-out "true" "" ""
    endpin
    pin 5621 exec-out "false" "" ""
    endpin
  endnode
  node 5622 "make_struct"
    pin 5623 data-in "field_2" "i32" "42"
    endpin
    pin 5624 data-in "field_10" "string" "Café"
    endpin
    pin 5625 data-in "field_27" "enum:4890" "18446744073709551615"
    endpin
    pin 5626 data-out "value" "struct:5290" ""
    endpin
  endnode
  node 5627 "member_set"
    meta "member" "5690"
    pin 5628 exec-in "in" "" ""
    endpin
    pin 5629 exec-out "then" "" ""
    endpin
    pin 5630 data-in "arg0" "struct:5292" ""
    endpin
  endnode
  node 5631 "return"
    pin 5632 exec-in "in" "" ""
    endpin
  endnode
  node 5633 "struct_get"
    meta "field" "1"
    pin 5634 data-in "input" "struct:5292" ""
    endpin
    pin 5635 data-out "value" "struct:5290" ""
    endpin
  endnode
  node 5636 "struct_with"
    meta "field" "1"
    pin 5637 data-in "input" "struct:5292" ""
    endpin
    pin 5638 data-in "replacement" "struct:5290" ""
    endpin
    pin 5639 data-out "value" "struct:5292" ""
    endpin
  endnode
  edge 5603 5608
  edge 5606 5634
  edge 5606 5637
  edge 5609 5618
  edge 5612 5614
  edge 5616 5619
  edge 5620 5628
  edge 5621 5632
  edge 5626 5638
  edge 5629 5632
  edge 5635 5611
  edge 5639 5630
endgraph
