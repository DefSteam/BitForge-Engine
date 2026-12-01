bitforge-source 2
asset 5000 class "Persistent enum state"
member 5090 variable "state" "enum:4890" "123"
endmember
graph 5001 event "Start running"
  node 5002 "entry"
    pin 5003 exec-out "then" "" ""
    endpin
  endnode
  node 5004 "local"
    pin 5005 data-in "initial" "enum:4890" ""
    endpin
    pin 5006 data-out "value" "enum:4890" ""
    endpin
  endnode
  node 5007 "member_get"
    meta "member" "5090"
    meta "result" "5004"
    pin 5008 exec-in "in" "" ""
    endpin
    pin 5009 exec-out "then" "" ""
    endpin
  endnode
  node 5010 "equal"
    pin 5011 data-in "left" "enum:4890" ""
    endpin
    pin 5012 data-in "right" "enum:4890" "123"
    endpin
    pin 5013 data-out "value" "bool" ""
    endpin
  endnode
  node 5014 "branch"
    pin 5015 exec-in "in" "" ""
    endpin
    pin 5016 data-in "condition" "bool" ""
    endpin
    pin 5017 exec-out "true" "" ""
    endpin
    pin 5018 exec-out "false" "" ""
    endpin
  endnode
  node 5019 "member_set"
    meta "member" "5090"
    pin 5020 exec-in "in" "" ""
    endpin
    pin 5021 exec-out "then" "" ""
    endpin
    pin 5022 data-in "arg0" "enum:4890" "18446744073709551615"
    endpin
  endnode
  node 5023 "return"
    pin 5024 exec-in "in" "" ""
    endpin
  endnode
  edge 5003 5008
  edge 5006 5011
  edge 5009 5015
  edge 5013 5016
  edge 5017 5020
  edge 5018 5024
  edge 5021 5024
endgraph
