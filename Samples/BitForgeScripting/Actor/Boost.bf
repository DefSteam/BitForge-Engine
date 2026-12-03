bitforge-source 2
asset 300 class "Speed Boost"
member 350 variable "boost_amount" "f32" "1.5"
endmember
graph 301 event "BoostActor"
  node 302 "entry"
    pin 303 exec-out "then" "" ""
    endpin
  endnode
  node 304 "native"
    meta "member" "1159628644098354033"
    meta "type" "15242933076416261847"
    pin 305 exec-in "in" "" ""
    endpin
    pin 306 exec-out "then" "" ""
    endpin
  endnode
  node 400 "local"
    pin 401 data-in "initial" "f32" "0"
    endpin
    pin 402 data-out "value" "f32" ""
    endpin
  endnode
  node 410 "member_get"
    meta "member" "350"
    meta "result" "400"
    pin 411 exec-in "in" "" ""
    endpin
    pin 412 exec-out "then" "" ""
    endpin
  endnode
  node 420 "member_set"
    meta "member" "350"
    pin 421 exec-in "in" "" ""
    endpin
    pin 422 data-in "arg0" "f32" ""
    endpin
    pin 423 exec-out "then" "" ""
    endpin
  endnode
  node 307 "return"
    pin 308 exec-in "in" "" ""
    endpin
  endnode
  edge 303 305
  edge 306 411
  edge 412 421
  edge 402 422
  edge 423 308
endgraph
graph 360 function "Read boost amount"
  node 361 "entry"
    pin 362 exec-out "then" "" ""
    endpin
  endnode
  node 363 "local"
    pin 364 data-in "initial" "f32" "0"
    endpin
    pin 365 data-out "value" "f32" ""
    endpin
  endnode
  node 366 "member_get"
    meta "member" "350"
    meta "result" "363"
    pin 367 exec-in "in" "" ""
    endpin
    pin 368 exec-out "then" "" ""
    endpin
  endnode
  node 369 "return"
    pin 370 exec-in "in" "" ""
    endpin
    pin 371 data-in "value" "f32" ""
    endpin
  endnode
  edge 362 367
  edge 365 371
  edge 368 370
endgraph
graph 380 function "Write boost amount"
  node 381 "entry"
    pin 382 exec-out "then" "" ""
    endpin
    pin 383 data-out "amount" "f32" ""
      meta "index" "0"
    endpin
  endnode
  node 384 "member_set"
    meta "member" "350"
    pin 385 exec-in "in" "" ""
    endpin
    pin 386 data-in "arg0" "f32" ""
    endpin
    pin 387 exec-out "then" "" ""
    endpin
  endnode
  node 388 "return"
    pin 389 exec-in "in" "" ""
    endpin
  endnode
  edge 382 385
  edge 383 386
  edge 387 389
endgraph
graph 320 function "Read move speed"
  node 321 "entry"
    pin 322 exec-out "then" "" ""
    endpin
  endnode
  node 323 "local"
    pin 324 data-in "initial" "f32" "0"
    endpin
    pin 325 data-out "value" "f32" ""
    endpin
  endnode
  node 326 "property_get"
    meta "member" "8490622926268029362"
    meta "result" "323"
    meta "type" "15242933076416261847"
    pin 327 exec-in "in" "" ""
    endpin
    pin 328 exec-out "then" "" ""
    endpin
  endnode
  node 329 "return"
    pin 330 exec-in "in" "" ""
    endpin
    pin 331 data-in "value" "f32" ""
    endpin
  endnode
  edge 322 327
  edge 325 331
  edge 328 330
endgraph
graph 340 function "Write move speed"
  node 341 "entry"
    pin 342 exec-out "then" "" ""
    endpin
    pin 343 data-out "speed" "f32" ""
      meta "index" "0"
    endpin
  endnode
  node 344 "property_set"
    meta "member" "8490622926268029362"
    meta "type" "15242933076416261847"
    pin 345 exec-in "in" "" ""
    endpin
    pin 346 data-in "arg0" "f32" ""
    endpin
    pin 347 exec-out "then" "" ""
    endpin
  endnode
  node 348 "return"
    pin 349 exec-in "in" "" ""
    endpin
  endnode
  edge 342 345
  edge 343 346
  edge 347 349
endgraph
graph 500 function "Read health"
  node 501 "entry"
    pin 502 exec-out "then" "" ""
    endpin
  endnode
  node 503 "local"
    pin 504 data-in "initial" "i32" "0"
    endpin
    pin 505 data-out "value" "i32" ""
    endpin
  endnode
  node 506 "property_get"
    meta "member" "11911054959452119741"
    meta "result" "503"
    meta "type" "15242933076416261847"
    pin 507 exec-in "in" "" ""
    endpin
    pin 508 exec-out "then" "" ""
    endpin
  endnode
  node 509 "return"
    pin 510 exec-in "in" "" ""
    endpin
    pin 511 data-in "value" "i32" ""
    endpin
  endnode
  edge 502 507
  edge 505 511
  edge 508 510
endgraph
graph 520 function "Write health"
  node 521 "entry"
    pin 522 exec-out "then" "" ""
    endpin
    pin 523 data-out "health" "i32" ""
      meta "index" "0"
    endpin
  endnode
  node 524 "property_set"
    meta "member" "11911054959452119741"
    meta "type" "15242933076416261847"
    pin 525 exec-in "in" "" ""
    endpin
    pin 526 data-in "arg0" "i32" ""
    endpin
    pin 527 exec-out "then" "" ""
    endpin
  endnode
  node 528 "return"
    pin 529 exec-in "in" "" ""
    endpin
  endnode
  edge 522 525
  edge 523 526
  edge 527 529
endgraph
graph 540 function "Read enabled"
  node 541 "entry"
    pin 542 exec-out "then" "" ""
    endpin
  endnode
  node 543 "local"
    pin 544 data-in "initial" "bool" "false"
    endpin
    pin 545 data-out "value" "bool" ""
    endpin
  endnode
  node 546 "property_get"
    meta "member" "15710536853131934176"
    meta "result" "543"
    meta "type" "15242933076416261847"
    pin 547 exec-in "in" "" ""
    endpin
    pin 548 exec-out "then" "" ""
    endpin
  endnode
  node 549 "return"
    pin 550 exec-in "in" "" ""
    endpin
    pin 551 data-in "value" "bool" ""
    endpin
  endnode
  edge 542 547
  edge 545 551
  edge 548 550
endgraph
graph 560 function "Write enabled"
  node 561 "entry"
    pin 562 exec-out "then" "" ""
    endpin
    pin 563 data-out "enabled" "bool" ""
      meta "index" "0"
    endpin
  endnode
  node 564 "property_set"
    meta "member" "15710536853131934176"
    meta "type" "15242933076416261847"
    pin 565 exec-in "in" "" ""
    endpin
    pin 566 data-in "arg0" "bool" ""
    endpin
    pin 567 exec-out "then" "" ""
    endpin
  endnode
  node 568 "return"
    pin 569 exec-in "in" "" ""
    endpin
  endnode
  edge 562 565
  edge 563 566
  edge 567 569
endgraph
graph 580 function "Try boost speed"
  node 581 "entry"
    pin 582 exec-out "then" "" ""
    endpin
  endnode
  node 583 "try_native"
    meta "member" "1159628644098354033"
    meta "type" "15242933076416261847"
    pin 584 exec-in "in" "" ""
    endpin
    pin 585 exec-out "success" "" ""
    endpin
    pin 586 exec-out "failure" "" ""
    endpin
  endnode
  node 587 "return"
    pin 588 exec-in "in" "" ""
    endpin
  endnode
  node 589 "return"
    pin 590 exec-in "in" "" ""
    endpin
  endnode
  edge 582 584
  edge 585 588
  edge 586 590
endgraph
