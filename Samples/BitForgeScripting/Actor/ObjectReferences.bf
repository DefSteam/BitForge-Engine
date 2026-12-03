bitforge-source 2
asset 390 class "Object References"
member 391 variable "target" "object" "null"
endmember
graph 680 function "Read object target"
  node 6801 "entry"
    pin 6802 exec-out "then" "" ""
    endpin
  endnode
  node 6803 "local"
    pin 6804 data-in "initial" "object" "null"
    endpin
    pin 6805 data-out "value" "object" ""
    endpin
  endnode
  node 6806 "member_get"
    meta "member" "391"
    meta "result" "6803"
    pin 6807 exec-in "in" "" ""
    endpin
    pin 6808 exec-out "then" "" ""
    endpin
  endnode
  node 6809 "return"
    pin 6810 exec-in "in" "" ""
    endpin
    pin 6811 data-in "value" "object" ""
    endpin
  endnode
  edge 6802 6807
  edge 6805 6811
  edge 6808 6810
endgraph
graph 690 function "Write object target"
  node 6901 "entry"
    pin 6902 exec-out "then" "" ""
    endpin
    pin 6903 data-out "target" "object" ""
      meta "index" "0"
    endpin
  endnode
  node 6904 "member_set"
    meta "member" "391"
    pin 6905 exec-in "in" "" ""
    endpin
    pin 6906 data-in "arg0" "object" ""
    endpin
    pin 6907 exec-out "then" "" ""
    endpin
  endnode
  node 6908 "return"
    pin 6909 exec-in "in" "" ""
    endpin
  endnode
  edge 6902 6905
  edge 6903 6906
  edge 6907 6909
endgraph
graph 720 event "Object reference update"
  node 7201 "entry"
    pin 7202 exec-out "then" "" ""
    endpin
  endnode
  node 7203 "return"
    pin 7204 exec-in "in" "" ""
    endpin
  endnode
  edge 7202 7204
endgraph
