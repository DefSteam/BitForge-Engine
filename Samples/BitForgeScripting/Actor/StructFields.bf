bitforge-source 2
asset 5400 class "Persistent item"
member 5490 variable "item" "struct:5290" ""
endmember
graph 5401 event "Populate empty item"
  node 5402 "entry"
    pin 5403 exec-out "then" "" ""
    endpin
  endnode
  node 5404 "local"
    pin 5405 data-in "initial" "struct:5290" ""
    endpin
    pin 5406 data-out "value" "struct:5290" ""
    endpin
  endnode
  node 5407 "member_get"
    meta "member" "5490"
    meta "result" "5404"
    pin 5408 exec-in "in" "" ""
    endpin
    pin 5409 exec-out "then" "" ""
    endpin
  endnode
  node 5410 "struct_get"
    meta "field" "2"
    pin 5411 data-in "input" "struct:5290" ""
    endpin
    pin 5412 data-out "value" "i32" ""
    endpin
  endnode
  node 5413 "equal"
    pin 5414 data-in "left" "i32" ""
    endpin
    pin 5415 data-in "right" "i32" "0"
    endpin
    pin 5416 data-out "value" "bool" ""
    endpin
  endnode
  node 5417 "branch"
    pin 5418 exec-in "in" "" ""
    endpin
    pin 5419 data-in "condition" "bool" ""
    endpin
    pin 5420 exec-out "true" "" ""
    endpin
    pin 5421 exec-out "false" "" ""
    endpin
  endnode
  node 5422 "make_struct"
    pin 5423 data-in "field_2" "i32" "42"
    endpin
    pin 5424 data-in "field_10" "string" "Café"
    endpin
    pin 5425 data-in "field_27" "enum:4890" "18446744073709551615"
    endpin
    pin 5426 data-out "value" "struct:5290" ""
    endpin
  endnode
  node 5427 "member_set"
    meta "member" "5490"
    pin 5428 exec-in "in" "" ""
    endpin
    pin 5429 exec-out "then" "" ""
    endpin
    pin 5430 data-in "arg0" "struct:5290" ""
    endpin
  endnode
  node 5431 "return"
    pin 5432 exec-in "in" "" ""
    endpin
  endnode
  edge 5403 5408
  edge 5406 5411
  edge 5409 5418
  edge 5412 5414
  edge 5416 5419
  edge 5420 5428
  edge 5421 5432
  edge 5426 5430
  edge 5429 5432
endgraph
