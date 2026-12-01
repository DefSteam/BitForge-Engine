bitforge-source 2
asset 900 class "Unsigned counter"
member 950 variable "count" "u32" "4294967295"
endmember
graph 901 event "Copy unsigned count"
  node 902 "entry"
    pin 903 exec-out "then" "" ""
    endpin
  endnode
  node 904 "local"
    pin 905 data-in "initial" "u32" "0"
    endpin
    pin 906 data-out "value" "u32" ""
    endpin
  endnode
  node 907 "member_get"
    meta "member" "950"
    meta "result" "904"
    pin 908 exec-in "in" "" ""
    endpin
    pin 909 exec-out "then" "" ""
    endpin
  endnode
  node 910 "member_set"
    meta "member" "950"
    pin 911 exec-in "in" "" ""
    endpin
    pin 912 data-in "arg0" "u32" ""
    endpin
    pin 913 exec-out "then" "" ""
    endpin
  endnode
  node 914 "return"
    pin 915 exec-in "in" "" ""
    endpin
  endnode
  edge 903 908
  edge 906 912
  edge 909 911
  edge 913 915
endgraph
