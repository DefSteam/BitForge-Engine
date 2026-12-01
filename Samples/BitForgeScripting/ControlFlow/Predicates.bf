bitforge-source 2
asset 3700 library "Boolean logic and comparisons"
graph 3701 function "bool_and bool"
  node 3702 "entry"
    pin 3703 exec-out "then" "" ""
    endpin
    pin 3704 data-out "left" "bool" ""
      meta "index" "0"
    endpin
    pin 3705 data-out "right" "bool" ""
      meta "index" "1"
    endpin
  endnode
  node 3706 "bool_and"
    pin 3707 data-in "left" "bool" ""
    endpin
    pin 3708 data-in "right" "bool" ""
    endpin
    pin 3709 data-out "value" "bool" ""
    endpin
  endnode
  node 3710 "return"
    pin 3711 exec-in "in" "" ""
    endpin
    pin 3712 data-in "value" "bool" ""
    endpin
  endnode
  edge 3703 3711
  edge 3704 3707
  edge 3705 3708
  edge 3709 3712
endgraph
graph 3721 function "bool_or bool"
  node 3722 "entry"
    pin 3723 exec-out "then" "" ""
    endpin
    pin 3724 data-out "left" "bool" ""
      meta "index" "0"
    endpin
    pin 3725 data-out "right" "bool" ""
      meta "index" "1"
    endpin
  endnode
  node 3726 "bool_or"
    pin 3727 data-in "left" "bool" ""
    endpin
    pin 3728 data-in "right" "bool" ""
    endpin
    pin 3729 data-out "value" "bool" ""
    endpin
  endnode
  node 3730 "return"
    pin 3731 exec-in "in" "" ""
    endpin
    pin 3732 data-in "value" "bool" ""
    endpin
  endnode
  edge 3723 3731
  edge 3724 3727
  edge 3725 3728
  edge 3729 3732
endgraph
graph 3741 function "bool_xor bool"
  node 3742 "entry"
    pin 3743 exec-out "then" "" ""
    endpin
    pin 3744 data-out "left" "bool" ""
      meta "index" "0"
    endpin
    pin 3745 data-out "right" "bool" ""
      meta "index" "1"
    endpin
  endnode
  node 3746 "bool_xor"
    pin 3747 data-in "left" "bool" ""
    endpin
    pin 3748 data-in "right" "bool" ""
    endpin
    pin 3749 data-out "value" "bool" ""
    endpin
  endnode
  node 3750 "return"
    pin 3751 exec-in "in" "" ""
    endpin
    pin 3752 data-in "value" "bool" ""
    endpin
  endnode
  edge 3743 3751
  edge 3744 3747
  edge 3745 3748
  edge 3749 3752
endgraph
graph 3761 function "equal bool"
  node 3762 "entry"
    pin 3763 exec-out "then" "" ""
    endpin
    pin 3764 data-out "left" "bool" ""
      meta "index" "0"
    endpin
    pin 3765 data-out "right" "bool" ""
      meta "index" "1"
    endpin
  endnode
  node 3766 "equal"
    pin 3767 data-in "left" "bool" ""
    endpin
    pin 3768 data-in "right" "bool" ""
    endpin
    pin 3769 data-out "value" "bool" ""
    endpin
  endnode
  node 3770 "return"
    pin 3771 exec-in "in" "" ""
    endpin
    pin 3772 data-in "value" "bool" ""
    endpin
  endnode
  edge 3763 3771
  edge 3764 3767
  edge 3765 3768
  edge 3769 3772
endgraph
graph 3781 function "not_equal f64"
  node 3782 "entry"
    pin 3783 exec-out "then" "" ""
    endpin
    pin 3784 data-out "left" "f64" ""
      meta "index" "0"
    endpin
    pin 3785 data-out "right" "f64" ""
      meta "index" "1"
    endpin
  endnode
  node 3786 "not_equal"
    pin 3787 data-in "left" "f64" ""
    endpin
    pin 3788 data-in "right" "f64" ""
    endpin
    pin 3789 data-out "value" "bool" ""
    endpin
  endnode
  node 3790 "return"
    pin 3791 exec-in "in" "" ""
    endpin
    pin 3792 data-in "value" "bool" ""
    endpin
  endnode
  edge 3783 3791
  edge 3784 3787
  edge 3785 3788
  edge 3789 3792
endgraph
graph 3801 function "less_equal f64"
  node 3802 "entry"
    pin 3803 exec-out "then" "" ""
    endpin
    pin 3804 data-out "left" "f64" ""
      meta "index" "0"
    endpin
    pin 3805 data-out "right" "f64" ""
      meta "index" "1"
    endpin
  endnode
  node 3806 "less_equal"
    pin 3807 data-in "left" "f64" ""
    endpin
    pin 3808 data-in "right" "f64" ""
    endpin
    pin 3809 data-out "value" "bool" ""
    endpin
  endnode
  node 3810 "return"
    pin 3811 exec-in "in" "" ""
    endpin
    pin 3812 data-in "value" "bool" ""
    endpin
  endnode
  edge 3803 3811
  edge 3804 3807
  edge 3805 3808
  edge 3809 3812
endgraph
graph 3821 function "greater u64"
  node 3822 "entry"
    pin 3823 exec-out "then" "" ""
    endpin
    pin 3824 data-out "left" "u64" ""
      meta "index" "0"
    endpin
    pin 3825 data-out "right" "u64" ""
      meta "index" "1"
    endpin
  endnode
  node 3826 "greater"
    pin 3827 data-in "left" "u64" ""
    endpin
    pin 3828 data-in "right" "u64" ""
    endpin
    pin 3829 data-out "value" "bool" ""
    endpin
  endnode
  node 3830 "return"
    pin 3831 exec-in "in" "" ""
    endpin
    pin 3832 data-in "value" "bool" ""
    endpin
  endnode
  edge 3823 3831
  edge 3824 3827
  edge 3825 3828
  edge 3829 3832
endgraph
graph 3841 function "greater_equal f32"
  node 3842 "entry"
    pin 3843 exec-out "then" "" ""
    endpin
    pin 3844 data-out "left" "f32" ""
      meta "index" "0"
    endpin
    pin 3845 data-out "right" "f32" ""
      meta "index" "1"
    endpin
  endnode
  node 3846 "greater_equal"
    pin 3847 data-in "left" "f32" ""
    endpin
    pin 3848 data-in "right" "f32" ""
    endpin
    pin 3849 data-out "value" "bool" ""
    endpin
  endnode
  node 3850 "return"
    pin 3851 exec-in "in" "" ""
    endpin
    pin 3852 data-in "value" "bool" ""
    endpin
  endnode
  edge 3843 3851
  edge 3844 3847
  edge 3845 3848
  edge 3849 3852
endgraph
graph 3861 function "equal f32"
  node 3862 "entry"
    pin 3863 exec-out "then" "" ""
    endpin
    pin 3864 data-out "left" "f32" ""
      meta "index" "0"
    endpin
    pin 3865 data-out "right" "f32" ""
      meta "index" "1"
    endpin
  endnode
  node 3866 "equal"
    pin 3867 data-in "left" "f32" ""
    endpin
    pin 3868 data-in "right" "f32" ""
    endpin
    pin 3869 data-out "value" "bool" ""
    endpin
  endnode
  node 3870 "return"
    pin 3871 exec-in "in" "" ""
    endpin
    pin 3872 data-in "value" "bool" ""
    endpin
  endnode
  edge 3863 3871
  edge 3864 3867
  edge 3865 3868
  edge 3869 3872
endgraph
graph 3881 function "less f64"
  node 3882 "entry"
    pin 3883 exec-out "then" "" ""
    endpin
    pin 3884 data-out "left" "f64" ""
      meta "index" "0"
    endpin
    pin 3885 data-out "right" "f64" ""
      meta "index" "1"
    endpin
  endnode
  node 3886 "less"
    pin 3887 data-in "left" "f64" ""
    endpin
    pin 3888 data-in "right" "f64" ""
    endpin
    pin 3889 data-out "value" "bool" ""
    endpin
  endnode
  node 3890 "return"
    pin 3891 exec-in "in" "" ""
    endpin
    pin 3892 data-in "value" "bool" ""
    endpin
  endnode
  edge 3883 3891
  edge 3884 3887
  edge 3885 3888
  edge 3889 3892
endgraph
graph 3901 function "Boolean NOT"
  node 3902 "entry"
    pin 3903 exec-out "then" "" ""
    endpin
    pin 3904 data-out "input" "bool" ""
      meta "index" "0"
    endpin
  endnode
  node 3905 "bool_not"
    pin 3906 data-in "input" "bool" ""
    endpin
    pin 3907 data-out "value" "bool" ""
    endpin
  endnode
  node 3908 "return"
    pin 3909 exec-in "in" "" ""
    endpin
    pin 3910 data-in "value" "bool" ""
    endpin
  endnode
  edge 3903 3909
  edge 3904 3906
  edge 3907 3910
endgraph
graph 3921 function "Both Boolean operands evaluate"
  node 3922 "entry"
    pin 3923 exec-out "then" "" ""
    endpin
    pin 3924 data-out "condition" "bool" ""
      meta "index" "0"
    endpin
    pin 3925 data-out "divisor" "i32" ""
      meta "index" "1"
    endpin
  endnode
  node 3926 "divide"
    pin 3927 data-in "left" "i32" "10"
    endpin
    pin 3928 data-in "right" "i32" ""
    endpin
    pin 3929 data-out "value" "i32" ""
    endpin
  endnode
  node 3930 "greater"
    pin 3931 data-in "left" "i32" ""
    endpin
    pin 3932 data-in "right" "i32" "1"
    endpin
    pin 3933 data-out "value" "bool" ""
    endpin
  endnode
  node 3934 "bool_and"
    pin 3935 data-in "left" "bool" ""
    endpin
    pin 3936 data-in "right" "bool" ""
    endpin
    pin 3937 data-out "value" "bool" ""
    endpin
  endnode
  node 3938 "return"
    pin 3939 exec-in "in" "" ""
    endpin
    pin 3940 data-in "value" "bool" ""
    endpin
  endnode
  edge 3923 3939
  edge 3924 3935
  edge 3925 3928
  edge 3929 3931
  edge 3933 3936
  edge 3937 3940
endgraph
graph 3951 function "Literal Boolean fold"
  node 3952 "entry"
    pin 3953 exec-out "then" "" ""
    endpin
  endnode
  node 3954 "greater_equal"
    pin 3955 data-in "left" "i32" "17"
    endpin
    pin 3956 data-in "right" "i32" "17"
    endpin
    pin 3957 data-out "value" "bool" ""
    endpin
  endnode
  node 3958 "bool_not"
    pin 3959 data-in "input" "bool" ""
    endpin
    pin 3960 data-out "value" "bool" ""
    endpin
  endnode
  node 3961 "return"
    pin 3962 exec-in "in" "" ""
    endpin
    pin 3963 data-in "value" "bool" ""
    endpin
  endnode
  edge 3953 3962
  edge 3957 3959
  edge 3960 3963
endgraph
