bitforge-source 2
asset 3400 library "Integer bit operations"
graph 3401 function "i32 shift left"
  node 3402 "entry"
    pin 3403 exec-out "then" "" ""
    endpin
    pin 3404 data-out "left" "i32" ""
      meta "index" "0"
    endpin
    pin 3405 data-out "right" "i32" ""
      meta "index" "1"
    endpin
  endnode
  node 3406 "shift_left"
    pin 3407 data-in "left" "i32" ""
    endpin
    pin 3408 data-in "right" "i32" ""
    endpin
    pin 3409 data-out "value" "i32" ""
    endpin
  endnode
  node 3410 "return"
    pin 3411 exec-in "in" "" ""
    endpin
    pin 3412 data-in "value" "i32" ""
    endpin
  endnode
  edge 3403 3411
  edge 3404 3407
  edge 3405 3408
  edge 3409 3412
endgraph
graph 3421 function "i32 shift right"
  node 3422 "entry"
    pin 3423 exec-out "then" "" ""
    endpin
    pin 3424 data-out "left" "i32" ""
      meta "index" "0"
    endpin
    pin 3425 data-out "right" "i32" ""
      meta "index" "1"
    endpin
  endnode
  node 3426 "shift_right"
    pin 3427 data-in "left" "i32" ""
    endpin
    pin 3428 data-in "right" "i32" ""
    endpin
    pin 3429 data-out "value" "i32" ""
    endpin
  endnode
  node 3430 "return"
    pin 3431 exec-in "in" "" ""
    endpin
    pin 3432 data-in "value" "i32" ""
    endpin
  endnode
  edge 3423 3431
  edge 3424 3427
  edge 3425 3428
  edge 3429 3432
endgraph
graph 3441 function "i64 shift right"
  node 3442 "entry"
    pin 3443 exec-out "then" "" ""
    endpin
    pin 3444 data-out "left" "i64" ""
      meta "index" "0"
    endpin
    pin 3445 data-out "right" "i32" ""
      meta "index" "1"
    endpin
  endnode
  node 3446 "shift_right"
    pin 3447 data-in "left" "i64" ""
    endpin
    pin 3448 data-in "right" "i32" ""
    endpin
    pin 3449 data-out "value" "i64" ""
    endpin
  endnode
  node 3450 "return"
    pin 3451 exec-in "in" "" ""
    endpin
    pin 3452 data-in "value" "i64" ""
    endpin
  endnode
  edge 3443 3451
  edge 3444 3447
  edge 3445 3448
  edge 3449 3452
endgraph
graph 3461 function "u32 shift right"
  node 3462 "entry"
    pin 3463 exec-out "then" "" ""
    endpin
    pin 3464 data-out "left" "u32" ""
      meta "index" "0"
    endpin
    pin 3465 data-out "right" "i32" ""
      meta "index" "1"
    endpin
  endnode
  node 3466 "shift_right"
    pin 3467 data-in "left" "u32" ""
    endpin
    pin 3468 data-in "right" "i32" ""
    endpin
    pin 3469 data-out "value" "u32" ""
    endpin
  endnode
  node 3470 "return"
    pin 3471 exec-in "in" "" ""
    endpin
    pin 3472 data-in "value" "u32" ""
    endpin
  endnode
  edge 3463 3471
  edge 3464 3467
  edge 3465 3468
  edge 3469 3472
endgraph
graph 3481 function "u64 shift left"
  node 3482 "entry"
    pin 3483 exec-out "then" "" ""
    endpin
    pin 3484 data-out "left" "u64" ""
      meta "index" "0"
    endpin
    pin 3485 data-out "right" "i32" ""
      meta "index" "1"
    endpin
  endnode
  node 3486 "shift_left"
    pin 3487 data-in "left" "u64" ""
    endpin
    pin 3488 data-in "right" "i32" ""
    endpin
    pin 3489 data-out "value" "u64" ""
    endpin
  endnode
  node 3490 "return"
    pin 3491 exec-in "in" "" ""
    endpin
    pin 3492 data-in "value" "u64" ""
    endpin
  endnode
  edge 3483 3491
  edge 3484 3487
  edge 3485 3488
  edge 3489 3492
endgraph
graph 3501 function "u64 shift right"
  node 3502 "entry"
    pin 3503 exec-out "then" "" ""
    endpin
    pin 3504 data-out "left" "u64" ""
      meta "index" "0"
    endpin
    pin 3505 data-out "right" "i32" ""
      meta "index" "1"
    endpin
  endnode
  node 3506 "shift_right"
    pin 3507 data-in "left" "u64" ""
    endpin
    pin 3508 data-in "right" "i32" ""
    endpin
    pin 3509 data-out "value" "u64" ""
    endpin
  endnode
  node 3510 "return"
    pin 3511 exec-in "in" "" ""
    endpin
    pin 3512 data-in "value" "u64" ""
    endpin
  endnode
  edge 3503 3511
  edge 3504 3507
  edge 3505 3508
  edge 3509 3512
endgraph
graph 3521 function "u64 bit and"
  node 3522 "entry"
    pin 3523 exec-out "then" "" ""
    endpin
    pin 3524 data-out "left" "u64" ""
      meta "index" "0"
    endpin
    pin 3525 data-out "right" "u64" ""
      meta "index" "1"
    endpin
  endnode
  node 3526 "bit_and"
    pin 3527 data-in "left" "u64" ""
    endpin
    pin 3528 data-in "right" "u64" ""
    endpin
    pin 3529 data-out "value" "u64" ""
    endpin
  endnode
  node 3530 "return"
    pin 3531 exec-in "in" "" ""
    endpin
    pin 3532 data-in "value" "u64" ""
    endpin
  endnode
  edge 3523 3531
  edge 3524 3527
  edge 3525 3528
  edge 3529 3532
endgraph
graph 3541 function "u64 bit or"
  node 3542 "entry"
    pin 3543 exec-out "then" "" ""
    endpin
    pin 3544 data-out "left" "u64" ""
      meta "index" "0"
    endpin
    pin 3545 data-out "right" "u64" ""
      meta "index" "1"
    endpin
  endnode
  node 3546 "bit_or"
    pin 3547 data-in "left" "u64" ""
    endpin
    pin 3548 data-in "right" "u64" ""
    endpin
    pin 3549 data-out "value" "u64" ""
    endpin
  endnode
  node 3550 "return"
    pin 3551 exec-in "in" "" ""
    endpin
    pin 3552 data-in "value" "u64" ""
    endpin
  endnode
  edge 3543 3551
  edge 3544 3547
  edge 3545 3548
  edge 3549 3552
endgraph
graph 3561 function "u64 bit xor"
  node 3562 "entry"
    pin 3563 exec-out "then" "" ""
    endpin
    pin 3564 data-out "left" "u64" ""
      meta "index" "0"
    endpin
    pin 3565 data-out "right" "u64" ""
      meta "index" "1"
    endpin
  endnode
  node 3566 "bit_xor"
    pin 3567 data-in "left" "u64" ""
    endpin
    pin 3568 data-in "right" "u64" ""
    endpin
    pin 3569 data-out "value" "u64" ""
    endpin
  endnode
  node 3570 "return"
    pin 3571 exec-in "in" "" ""
    endpin
    pin 3572 data-in "value" "u64" ""
    endpin
  endnode
  edge 3563 3571
  edge 3564 3567
  edge 3565 3568
  edge 3569 3572
endgraph
graph 3581 function "u32 bit not"
  node 3582 "entry"
    pin 3583 exec-out "then" "" ""
    endpin
    pin 3584 data-out "input" "u32" ""
      meta "index" "0"
    endpin
  endnode
  node 3586 "bit_not"
    pin 3587 data-in "input" "u32" ""
    endpin
    pin 3589 data-out "value" "u32" ""
    endpin
  endnode
  node 3590 "return"
    pin 3591 exec-in "in" "" ""
    endpin
    pin 3592 data-in "value" "u32" ""
    endpin
  endnode
  edge 3583 3591
  edge 3584 3587
  edge 3589 3592
endgraph
graph 3601 function "i64 bit not"
  node 3602 "entry"
    pin 3603 exec-out "then" "" ""
    endpin
  endnode
  node 3606 "bit_not"
    pin 3607 data-in "input" "i64" "-9223372036854775808"
    endpin
    pin 3609 data-out "value" "i64" ""
    endpin
  endnode
  node 3610 "return"
    pin 3611 exec-in "in" "" ""
    endpin
    pin 3612 data-in "value" "i64" ""
    endpin
  endnode
  edge 3603 3611
  edge 3609 3612
endgraph
graph 3621 function "u32 shift left"
  node 3622 "entry"
    pin 3623 exec-out "then" "" ""
    endpin
  endnode
  node 3626 "shift_left"
    pin 3627 data-in "left" "u32" "1"
    endpin
    pin 3628 data-in "right" "i32" "32"
    endpin
    pin 3629 data-out "value" "u32" ""
    endpin
  endnode
  node 3630 "return"
    pin 3631 exec-in "in" "" ""
    endpin
    pin 3632 data-in "value" "u32" ""
    endpin
  endnode
  edge 3623 3631
  edge 3629 3632
endgraph
