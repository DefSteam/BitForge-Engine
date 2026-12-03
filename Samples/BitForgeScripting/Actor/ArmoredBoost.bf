bitforge-source 2
asset 8000 class "Armored Boost"
meta "base_class" "300"
member 8500 variable "armor" "i32" "3"
endmember
graph 8010 event "Initialize actor"
  node 8011 "entry"
    pin 8012 exec-out "then" "" ""
    endpin
  endnode
  node 8013 "return"
    pin 8014 exec-in "in" "" ""
    endpin
  endnode
  edge 8012 8014
endgraph
graph 8060 event "Verify inherited base access"
  node 8061 "entry"
    pin 8062 exec-out "then" "" ""
    endpin
  endnode
  node 8101 "local"
    pin 8102 data-in "initial" "f32" "0"
    endpin
    pin 8103 data-out "value" "f32" ""
    endpin
  endnode
  node 8110 "call"
    meta "asset" "300"
    meta "graph" "360"
    meta "result" "8101"
    pin 8111 exec-in "in" "" ""
    endpin
    pin 8112 exec-out "then" "" ""
    endpin
  endnode
  node 8120 "member_set"
    meta "member" "350"
    pin 8121 exec-in "in" "" ""
    endpin
    pin 8122 data-in "arg0" "f32" ""
    endpin
    pin 8123 exec-out "then" "" ""
    endpin
  endnode
  node 8063 "return"
    pin 8064 exec-in "in" "" ""
    endpin
  endnode
  edge 8062 8111
  edge 8112 8121
  edge 8103 8122
  edge 8123 8064
endgraph
graph 8020 function "Read inherited boost amount"
  node 8021 "entry"
    pin 8022 exec-out "then" "" ""
    endpin
  endnode
  node 8023 "local"
    pin 8024 data-in "initial" "f32" "0"
    endpin
    pin 8025 data-out "value" "f32" ""
    endpin
  endnode
  node 8026 "member_get"
    meta "member" "350"
    meta "result" "8023"
    pin 8027 exec-in "in" "" ""
    endpin
    pin 8028 exec-out "then" "" ""
    endpin
  endnode
  node 8029 "return"
    pin 8030 exec-in "in" "" ""
    endpin
    pin 8031 data-in "value" "f32" ""
    endpin
  endnode
  edge 8022 8027
  edge 8025 8031
  edge 8028 8030
endgraph
graph 8040 function "Write inherited boost amount"
  node 8041 "entry"
    pin 8042 exec-out "then" "" ""
    endpin
    pin 8043 data-out "amount" "f32" ""
      meta "index" "0"
    endpin
  endnode
  node 8044 "member_set"
    meta "member" "350"
    pin 8045 exec-in "in" "" ""
    endpin
    pin 8046 data-in "arg0" "f32" ""
    endpin
    pin 8047 exec-out "then" "" ""
    endpin
  endnode
  node 8048 "return"
    pin 8049 exec-in "in" "" ""
    endpin
  endnode
  edge 8042 8045
  edge 8043 8046
  edge 8047 8049
endgraph
