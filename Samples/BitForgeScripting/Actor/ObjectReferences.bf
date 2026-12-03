bitforge-source 4
asset 390 class "Object References"
member 5394 struct "Strong target link" "" ""
  meta "1" "Target:strong_object"
endmember
member 391 variable "target" "object" "null"
endmember
member 392 variable "strong_target" "strong_object" "null"
endmember
member 393 variable "strong_link" "struct:5394" ""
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
graph 730 function "Retain managed object"
  node 7301 "entry"
    pin 7302 exec-out "then" "" ""
    endpin
    pin 7303 data-out "target" "object" ""
      meta "index" "0"
    endpin
  endnode
  node 7304 "local"
    pin 7305 data-in "initial" "strong_object" "null"
    endpin
    pin 7306 data-out "value" "strong_object" ""
    endpin
  endnode
  node 7307 "native"
    meta "member" "11439710825021432257"
    meta "result" "7304"
    meta "type" "17747688302879030458"
    pin 7308 exec-in "in" "" ""
    endpin
    pin 7309 data-in "arg0" "object" ""
    endpin
    pin 7310 exec-out "then" "" ""
    endpin
  endnode
  node 7311 "return"
    pin 7312 exec-in "in" "" ""
    endpin
    pin 7313 data-in "value" "strong_object" ""
    endpin
  endnode
  edge 7302 7308
  edge 7303 7309
  edge 7306 7313
  edge 7310 7312
endgraph
graph 740 function "Weaken strong object"
  node 7401 "entry"
    pin 7402 exec-out "then" "" ""
    endpin
    pin 7403 data-out "target" "strong_object" ""
      meta "index" "0"
    endpin
  endnode
  node 7404 "local"
    pin 7405 data-in "initial" "object" "null"
    endpin
    pin 7406 data-out "value" "object" ""
    endpin
  endnode
  node 7407 "native"
    meta "member" "11012348760864452519"
    meta "result" "7404"
    meta "type" "17747688302879030458"
    pin 7408 exec-in "in" "" ""
    endpin
    pin 7409 data-in "arg0" "strong_object" ""
    endpin
    pin 7410 exec-out "then" "" ""
    endpin
  endnode
  node 7411 "return"
    pin 7412 exec-in "in" "" ""
    endpin
    pin 7413 data-in "value" "object" ""
    endpin
  endnode
  edge 7402 7408
  edge 7403 7409
  edge 7406 7413
  edge 7410 7412
endgraph
graph 750 event "Retain target during update"
  node 7501 "entry"
    pin 7502 exec-out "then" "" ""
    endpin
  endnode
  node 7503 "local"
    pin 7504 data-in "initial" "object" "null"
    endpin
    pin 7505 data-out "value" "object" ""
    endpin
  endnode
  node 7506 "member_get"
    meta "member" "391"
    meta "result" "7503"
    pin 7507 exec-in "in" "" ""
    endpin
    pin 7508 exec-out "then" "" ""
    endpin
  endnode
  node 7510 "local"
    pin 7511 data-in "initial" "strong_object" "null"
    endpin
    pin 7512 data-out "value" "strong_object" ""
    endpin
  endnode
  node 7513 "native"
    meta "member" "11439710825021432257"
    meta "result" "7510"
    meta "type" "17747688302879030458"
    pin 7514 exec-in "in" "" ""
    endpin
    pin 7515 data-in "arg0" "object" ""
    endpin
    pin 7516 exec-out "then" "" ""
    endpin
  endnode
  node 7517 "return"
    pin 7518 exec-in "in" "" ""
    endpin
  endnode
  edge 7502 7507
  edge 7505 7515
  edge 7508 7514
  edge 7516 7518
endgraph
graph 760 function "Write strong object target"
  node 7601 "entry"
    pin 7602 exec-out "then" "" ""
    endpin
    pin 7603 data-out "target" "strong_object" ""
      meta "index" "0"
    endpin
  endnode
  node 7604 "member_set"
    meta "member" "392"
    pin 7605 exec-in "in" "" ""
    endpin
    pin 7606 data-in "arg0" "strong_object" ""
    endpin
    pin 7607 exec-out "then" "" ""
    endpin
  endnode
  node 7608 "return"
    pin 7609 exec-in "in" "" ""
    endpin
  endnode
  edge 7602 7605
  edge 7603 7606
  edge 7607 7609
endgraph
graph 770 function "Read strong object target"
  node 7701 "entry"
    pin 7702 exec-out "then" "" ""
    endpin
  endnode
  node 7703 "local"
    pin 7704 data-in "initial" "strong_object" "null"
    endpin
    pin 7705 data-out "value" "strong_object" ""
    endpin
  endnode
  node 7706 "member_get"
    meta "member" "392"
    meta "result" "7703"
    pin 7707 exec-in "in" "" ""
    endpin
    pin 7708 exec-out "then" "" ""
    endpin
  endnode
  node 7709 "return"
    pin 7710 exec-in "in" "" ""
    endpin
    pin 7711 data-in "value" "strong_object" ""
    endpin
  endnode
  edge 7702 7707
  edge 7705 7711
  edge 7708 7710
endgraph
graph 780 function "Write nested strong object target"
  node 7801 "entry"
    pin 7802 exec-out "then" "" ""
    endpin
    pin 7803 data-out "link" "struct:5394" ""
      meta "index" "0"
    endpin
  endnode
  node 7804 "member_set"
    meta "member" "393"
    pin 7805 exec-in "in" "" ""
    endpin
    pin 7806 data-in "arg0" "struct:5394" ""
    endpin
    pin 7807 exec-out "then" "" ""
    endpin
  endnode
  node 7808 "return"
    pin 7809 exec-in "in" "" ""
    endpin
  endnode
  edge 7802 7805
  edge 7803 7806
  edge 7807 7809
endgraph
graph 790 function "Read nested strong object target"
  node 7901 "entry"
    pin 7902 exec-out "then" "" ""
    endpin
  endnode
  node 7903 "local"
    pin 7904 data-in "initial" "struct:5394" ""
    endpin
    pin 7905 data-out "value" "struct:5394" ""
    endpin
  endnode
  node 7906 "member_get"
    meta "member" "393"
    meta "result" "7903"
    pin 7907 exec-in "in" "" ""
    endpin
    pin 7908 exec-out "then" "" ""
    endpin
  endnode
  node 7909 "return"
    pin 7910 exec-in "in" "" ""
    endpin
    pin 7911 data-in "value" "struct:5394" ""
    endpin
  endnode
  edge 7902 7907
  edge 7905 7911
  edge 7908 7910
endgraph
