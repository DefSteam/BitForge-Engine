bitforge-source 2
asset 700 library "Unsigned arithmetic"
graph 701 function "Add"
  node 702 "entry"
    pin 703 exec-out "then" "" ""
    endpin
    pin 704 data-out "left" "u32" ""
      meta "index" "0"
    endpin
    pin 705 data-out "right" "u32" ""
      meta "index" "1"
    endpin
  endnode
  node 706 "add"
    pin 707 data-in "left" "u32" ""
    endpin
    pin 708 data-in "right" "u32" ""
    endpin
    pin 709 data-out "value" "u32" ""
    endpin
  endnode
  node 710 "return"
    pin 711 exec-in "in" "" ""
    endpin
    pin 712 data-in "value" "u32" ""
    endpin
  endnode
  edge 703 711
  edge 704 707
  edge 705 708
  edge 709 712
endgraph
graph 720 function "Subtract"
  node 721 "entry"
    pin 722 exec-out "then" "" ""
    endpin
    pin 723 data-out "left" "u32" ""
      meta "index" "0"
    endpin
    pin 724 data-out "right" "u32" ""
      meta "index" "1"
    endpin
  endnode
  node 725 "subtract"
    pin 726 data-in "left" "u32" ""
    endpin
    pin 727 data-in "right" "u32" ""
    endpin
    pin 728 data-out "value" "u32" ""
    endpin
  endnode
  node 729 "return"
    pin 730 exec-in "in" "" ""
    endpin
    pin 731 data-in "value" "u32" ""
    endpin
  endnode
  edge 722 730
  edge 723 726
  edge 724 727
  edge 728 731
endgraph
graph 740 function "Multiply"
  node 741 "entry"
    pin 742 exec-out "then" "" ""
    endpin
    pin 743 data-out "left" "u32" ""
      meta "index" "0"
    endpin
    pin 744 data-out "right" "u32" ""
      meta "index" "1"
    endpin
  endnode
  node 745 "multiply"
    pin 746 data-in "left" "u32" ""
    endpin
    pin 747 data-in "right" "u32" ""
    endpin
    pin 748 data-out "value" "u32" ""
    endpin
  endnode
  node 749 "return"
    pin 750 exec-in "in" "" ""
    endpin
    pin 751 data-in "value" "u32" ""
    endpin
  endnode
  edge 742 750
  edge 743 746
  edge 744 747
  edge 748 751
endgraph
graph 760 function "Divide"
  node 761 "entry"
    pin 762 exec-out "then" "" ""
    endpin
    pin 763 data-out "left" "u32" ""
      meta "index" "0"
    endpin
    pin 764 data-out "right" "u32" ""
      meta "index" "1"
    endpin
  endnode
  node 765 "divide"
    pin 766 data-in "left" "u32" ""
    endpin
    pin 767 data-in "right" "u32" ""
    endpin
    pin 768 data-out "value" "u32" ""
    endpin
  endnode
  node 769 "return"
    pin 770 exec-in "in" "" ""
    endpin
    pin 771 data-in "value" "u32" ""
    endpin
  endnode
  edge 762 770
  edge 763 766
  edge 764 767
  edge 768 771
endgraph
graph 780 function "Less"
  node 781 "entry"
    pin 782 exec-out "then" "" ""
    endpin
    pin 783 data-out "left" "u32" ""
      meta "index" "0"
    endpin
    pin 784 data-out "right" "u32" ""
      meta "index" "1"
    endpin
  endnode
  node 785 "less"
    pin 786 data-in "left" "u32" ""
    endpin
    pin 787 data-in "right" "u32" ""
    endpin
    pin 788 data-out "value" "bool" ""
    endpin
  endnode
  node 789 "return"
    pin 790 exec-in "in" "" ""
    endpin
    pin 791 data-in "value" "bool" ""
    endpin
  endnode
  edge 782 790
  edge 783 786
  edge 784 787
  edge 788 791
endgraph
graph 800 function "Equal"
  node 801 "entry"
    pin 802 exec-out "then" "" ""
    endpin
    pin 803 data-out "left" "u32" ""
      meta "index" "0"
    endpin
    pin 804 data-out "right" "u32" ""
      meta "index" "1"
    endpin
  endnode
  node 805 "equal"
    pin 806 data-in "left" "u32" ""
    endpin
    pin 807 data-in "right" "u32" ""
    endpin
    pin 808 data-out "value" "bool" ""
    endpin
  endnode
  node 809 "return"
    pin 810 exec-in "in" "" ""
    endpin
    pin 811 data-in "value" "bool" ""
    endpin
  endnode
  edge 802 810
  edge 803 806
  edge 804 807
  edge 808 811
endgraph
graph 820 function "Largest unsigned constant"
  node 821 "entry"
    pin 822 exec-out "then" "" ""
    endpin
  endnode
  node 825 "add"
    pin 826 data-in "left" "u32" "4294967294"
    endpin
    pin 827 data-in "right" "u32" "1"
    endpin
    pin 828 data-out "value" "u32" ""
    endpin
  endnode
  node 829 "return"
    pin 830 exec-in "in" "" ""
    endpin
    pin 831 data-in "value" "u32" ""
    endpin
  endnode
  edge 822 830
  edge 828 831
endgraph
graph 840 function "Call unsigned add"
  node 841 "entry"
    pin 842 exec-out "then" "" ""
    endpin
    pin 843 data-out "left" "u32" ""
      meta "index" "0"
    endpin
    pin 844 data-out "right" "u32" ""
      meta "index" "1"
    endpin
  endnode
  node 845 "local"
    pin 846 data-in "initial" "u32" "0"
    endpin
    pin 847 data-out "value" "u32" ""
    endpin
  endnode
  node 848 "call"
    meta "graph" "701"
    meta "result" "845"
    pin 849 exec-in "in" "" ""
    endpin
    pin 850 data-in "arg0" "u32" ""
    endpin
    pin 851 data-in "arg1" "u32" ""
    endpin
    pin 852 exec-out "then" "" ""
    endpin
  endnode
  node 853 "return"
    pin 854 exec-in "in" "" ""
    endpin
    pin 855 data-in "value" "u32" ""
    endpin
  endnode
  edge 842 849
  edge 843 850
  edge 844 851
  edge 847 855
  edge 852 854
endgraph
