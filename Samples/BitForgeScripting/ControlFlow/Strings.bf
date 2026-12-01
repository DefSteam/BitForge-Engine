bitforge-source 2
asset 4400 library "String values"
graph 4401 function "Echo"
  node 4402 "entry"
    pin 4403 exec-out "then" "" ""
    endpin
    pin 4404 data-out "text" "string" ""
      meta "default" "Café \"quote\" \\ path"
      meta "index" "0"
    endpin
  endnode
  node 4405 "return"
    pin 4406 exec-in "in" "" ""
    endpin
    pin 4407 data-in "value" "string" ""
    endpin
  endnode
  edge 4403 4406
  edge 4404 4407
endgraph
graph 4421 function "Forward default through a local"
  node 4422 "entry"
    pin 4423 exec-out "then" "" ""
    endpin
  endnode
  node 4424 "local"
    pin 4425 data-in "initial" "string" "initial"
    endpin
    pin 4426 data-out "value" "string" ""
    endpin
  endnode
  node 4427 "call"
    meta "graph" "4401"
    meta "result" "4424"
    pin 4428 exec-in "in" "" ""
    endpin
    pin 4429 exec-out "then" "" ""
    endpin
  endnode
  node 4430 "return"
    pin 4431 exec-in "in" "" ""
    endpin
    pin 4432 data-in "value" "string" ""
    endpin
  endnode
  edge 4423 4428
  edge 4426 4432
  edge 4429 4431
endgraph
graph 4441 function "Equal text"
  node 4442 "entry"
    pin 4443 exec-out "then" "" ""
    endpin
    pin 4444 data-out "text" "string" ""
      meta "index" "0"
    endpin
  endnode
  node 4445 "equal"
    pin 4446 data-in "left" "string" ""
    endpin
    pin 4447 data-in "right" "string" "Café \"quote\" \\ path"
    endpin
    pin 4448 data-out "value" "bool" ""
    endpin
  endnode
  node 4449 "return"
    pin 4450 exec-in "in" "" ""
    endpin
    pin 4451 data-in "value" "bool" ""
    endpin
  endnode
  edge 4443 4450
  edge 4444 4446
  edge 4448 4451
endgraph
graph 4461 function "Empty string"
  node 4462 "entry"
    pin 4463 exec-out "then" "" ""
    endpin
  endnode
  node 4464 "return"
    pin 4465 exec-in "in" "" ""
    endpin
    pin 4466 data-in "value" "string" ""
    endpin
  endnode
  edge 4463 4465
endgraph
graph 4481 function "Concatenate text"
  node 4482 "entry"
    pin 4483 exec-out "then" "" ""
    endpin
    pin 4484 data-out "first" "string" ""
      meta "index" "0"
    endpin
    pin 4485 data-out "second" "string" ""
      meta "index" "1"
    endpin
  endnode
  node 4486 "string_concat"
    pin 4487 data-in "left" "string" ""
    endpin
    pin 4488 data-in "right" "string" ""
    endpin
    pin 4489 data-out "value" "string" ""
    endpin
  endnode
  node 4490 "return"
    pin 4491 exec-in "in" "" ""
    endpin
    pin 4492 data-in "value" "string" ""
    endpin
  endnode
  edge 4483 4491
  edge 4484 4487
  edge 4485 4488
  edge 4489 4492
endgraph
graph 4501 function "Byte length"
  node 4502 "entry"
    pin 4503 exec-out "then" "" ""
    endpin
    pin 4504 data-out "text" "string" ""
      meta "index" "0"
    endpin
  endnode
  node 4505 "string_byte_length"
    pin 4506 data-in "input" "string" ""
    endpin
    pin 4507 data-out "value" "i32" ""
    endpin
  endnode
  node 4508 "return"
    pin 4509 exec-in "in" "" ""
    endpin
    pin 4510 data-in "value" "i32" ""
    endpin
  endnode
  edge 4503 4509
  edge 4504 4506
  edge 4507 4510
endgraph
graph 4521 function "Concatenated literal byte length"
  node 4522 "entry"
    pin 4523 exec-out "then" "" ""
    endpin
  endnode
  node 4524 "string_concat"
    pin 4525 data-in "left" "string" "Café"
    endpin
    pin 4526 data-in "right" "string" " λ"
    endpin
    pin 4527 data-out "value" "string" ""
    endpin
  endnode
  node 4528 "string_byte_length"
    pin 4529 data-in "input" "string" ""
    endpin
    pin 4530 data-out "value" "i32" ""
    endpin
  endnode
  node 4531 "return"
    pin 4532 exec-in "in" "" ""
    endpin
    pin 4533 data-in "value" "i32" ""
    endpin
  endnode
  edge 4523 4532
  edge 4527 4529
  edge 4530 4533
endgraph
