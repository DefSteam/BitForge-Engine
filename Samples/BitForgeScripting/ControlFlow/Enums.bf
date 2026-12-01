bitforge-source 3
asset 4800 library "Nominal enums"
member 4890 enum "State" "" ""
  meta "123" "Idle"
  meta "18446744073709551615" "Running"
endmember
member 4891 enum "Other" "" ""
  meta "123" "Waiting"
  meta "18446744073709551615" "Finished"
endmember
graph 4801 function "Default state"
  node 4802 "entry"
    pin 4803 exec-out "then" "" ""
    endpin
    pin 4804 data-out "value" "enum:4890" ""
      meta "default" "18446744073709551615"
      meta "index" "0"
    endpin
  endnode
  node 4805 "return"
    pin 4806 exec-in "in" "" ""
    endpin
    pin 4807 data-in "value" "enum:4890" ""
    endpin
  endnode
  edge 4803 4806
  edge 4804 4807
endgraph
graph 4841 function "Is running"
  node 4842 "entry"
    pin 4843 exec-out "then" "" ""
    endpin
    pin 4844 data-out "state" "enum:4890" ""
      meta "index" "0"
    endpin
  endnode
  node 4845 "equal"
    pin 4846 data-in "left" "enum:4890" ""
    endpin
    pin 4847 data-in "right" "enum:4890" "18446744073709551615"
    endpin
    pin 4848 data-out "value" "bool" ""
    endpin
  endnode
  node 4849 "return"
    pin 4850 exec-in "in" "" ""
    endpin
    pin 4851 data-in "value" "bool" ""
    endpin
  endnode
  edge 4843 4850
  edge 4844 4846
  edge 4848 4851
endgraph
