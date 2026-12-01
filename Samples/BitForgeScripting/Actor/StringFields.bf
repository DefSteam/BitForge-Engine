bitforge-source 2
asset 4600 class "Persistent string fields"
member 4690 variable "message" "string" "Café"
endmember
member 4691 variable "enabled" "bool" "true"
endmember
graph 4601 event "Append status"
  node 4602 "entry"
    pin 4603 exec-out "then" "" ""
    endpin
  endnode
  node 4604 "local"
    pin 4605 data-in "initial" "string" ""
    endpin
    pin 4606 data-out "value" "string" ""
    endpin
  endnode
  node 4607 "member_get"
    meta "member" "4690"
    meta "result" "4604"
    pin 4608 exec-in "in" "" ""
    endpin
    pin 4609 exec-out "then" "" ""
    endpin
  endnode
  node 4610 "string_concat"
    pin 4611 data-in "left" "string" ""
    endpin
    pin 4612 data-in "right" "string" " λ"
    endpin
    pin 4613 data-out "value" "string" ""
    endpin
  endnode
  node 4614 "member_set"
    meta "member" "4690"
    pin 4615 exec-in "in" "" ""
    endpin
    pin 4616 exec-out "then" "" ""
    endpin
    pin 4617 data-in "arg0" "string" ""
    endpin
  endnode
  node 4618 "return"
    pin 4619 exec-in "in" "" ""
    endpin
  endnode
  edge 4603 4608
  edge 4606 4611
  edge 4609 4615
  edge 4613 4617
  edge 4616 4619
endgraph
