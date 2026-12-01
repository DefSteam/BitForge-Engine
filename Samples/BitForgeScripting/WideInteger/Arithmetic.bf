bitforge-source 2
asset 4000 library "Remainder and negation"
graph 4001 function "i32 remainder"
  node 4002 "entry"
    pin 4003 exec-out "then" "" ""
    endpin
    pin 4004 data-out "left" "i32" ""
      meta "index" "0"
    endpin
    pin 4005 data-out "right" "i32" ""
      meta "index" "1"
    endpin
  endnode
  node 4006 "remainder"
    pin 4007 data-in "left" "i32" ""
    endpin
    pin 4008 data-in "right" "i32" ""
    endpin
    pin 4009 data-out "value" "i32" ""
    endpin
  endnode
  node 4010 "return"
    pin 4011 exec-in "in" "" ""
    endpin
    pin 4012 data-in "value" "i32" ""
    endpin
  endnode
  edge 4003 4011
  edge 4004 4007
  edge 4005 4008
  edge 4009 4012
endgraph
graph 4021 function "i64 remainder"
  node 4022 "entry"
    pin 4023 exec-out "then" "" ""
    endpin
    pin 4024 data-out "left" "i64" ""
      meta "index" "0"
    endpin
    pin 4025 data-out "right" "i64" ""
      meta "index" "1"
    endpin
  endnode
  node 4026 "remainder"
    pin 4027 data-in "left" "i64" ""
    endpin
    pin 4028 data-in "right" "i64" ""
    endpin
    pin 4029 data-out "value" "i64" ""
    endpin
  endnode
  node 4030 "return"
    pin 4031 exec-in "in" "" ""
    endpin
    pin 4032 data-in "value" "i64" ""
    endpin
  endnode
  edge 4023 4031
  edge 4024 4027
  edge 4025 4028
  edge 4029 4032
endgraph
graph 4041 function "u32 remainder"
  node 4042 "entry"
    pin 4043 exec-out "then" "" ""
    endpin
    pin 4044 data-out "left" "u32" ""
      meta "index" "0"
    endpin
    pin 4045 data-out "right" "u32" ""
      meta "index" "1"
    endpin
  endnode
  node 4046 "remainder"
    pin 4047 data-in "left" "u32" ""
    endpin
    pin 4048 data-in "right" "u32" ""
    endpin
    pin 4049 data-out "value" "u32" ""
    endpin
  endnode
  node 4050 "return"
    pin 4051 exec-in "in" "" ""
    endpin
    pin 4052 data-in "value" "u32" ""
    endpin
  endnode
  edge 4043 4051
  edge 4044 4047
  edge 4045 4048
  edge 4049 4052
endgraph
graph 4061 function "u64 remainder"
  node 4062 "entry"
    pin 4063 exec-out "then" "" ""
    endpin
    pin 4064 data-out "left" "u64" ""
      meta "index" "0"
    endpin
    pin 4065 data-out "right" "u64" ""
      meta "index" "1"
    endpin
  endnode
  node 4066 "remainder"
    pin 4067 data-in "left" "u64" ""
    endpin
    pin 4068 data-in "right" "u64" ""
    endpin
    pin 4069 data-out "value" "u64" ""
    endpin
  endnode
  node 4070 "return"
    pin 4071 exec-in "in" "" ""
    endpin
    pin 4072 data-in "value" "u64" ""
    endpin
  endnode
  edge 4063 4071
  edge 4064 4067
  edge 4065 4068
  edge 4069 4072
endgraph
graph 4081 function "i32 negate"
  node 4082 "entry"
    pin 4083 exec-out "then" "" ""
    endpin
    pin 4084 data-out "input" "i32" ""
      meta "index" "0"
    endpin
  endnode
  node 4085 "negate"
    pin 4086 data-in "input" "i32" ""
    endpin
    pin 4087 data-out "value" "i32" ""
    endpin
  endnode
  node 4088 "return"
    pin 4089 exec-in "in" "" ""
    endpin
    pin 4090 data-in "value" "i32" ""
    endpin
  endnode
  edge 4083 4089
  edge 4084 4086
  edge 4087 4090
endgraph
graph 4101 function "i64 negate"
  node 4102 "entry"
    pin 4103 exec-out "then" "" ""
    endpin
    pin 4104 data-out "input" "i64" ""
      meta "index" "0"
    endpin
  endnode
  node 4105 "negate"
    pin 4106 data-in "input" "i64" ""
    endpin
    pin 4107 data-out "value" "i64" ""
    endpin
  endnode
  node 4108 "return"
    pin 4109 exec-in "in" "" ""
    endpin
    pin 4110 data-in "value" "i64" ""
    endpin
  endnode
  edge 4103 4109
  edge 4104 4106
  edge 4107 4110
endgraph
graph 4121 function "f32 negate"
  node 4122 "entry"
    pin 4123 exec-out "then" "" ""
    endpin
    pin 4124 data-out "input" "f32" ""
      meta "index" "0"
    endpin
  endnode
  node 4125 "negate"
    pin 4126 data-in "input" "f32" ""
    endpin
    pin 4127 data-out "value" "f32" ""
    endpin
  endnode
  node 4128 "return"
    pin 4129 exec-in "in" "" ""
    endpin
    pin 4130 data-in "value" "f32" ""
    endpin
  endnode
  edge 4123 4129
  edge 4124 4126
  edge 4127 4130
endgraph
graph 4141 function "f64 negate"
  node 4142 "entry"
    pin 4143 exec-out "then" "" ""
    endpin
    pin 4144 data-out "input" "f64" ""
      meta "index" "0"
    endpin
  endnode
  node 4145 "negate"
    pin 4146 data-in "input" "f64" ""
    endpin
    pin 4147 data-out "value" "f64" ""
    endpin
  endnode
  node 4148 "return"
    pin 4149 exec-in "in" "" ""
    endpin
    pin 4150 data-in "value" "f64" ""
    endpin
  endnode
  edge 4143 4149
  edge 4144 4146
  edge 4147 4150
endgraph
graph 4161 function "i32 remainder literals"
  node 4162 "entry"
    pin 4163 exec-out "then" "" ""
    endpin
  endnode
  node 4164 "remainder"
    pin 4165 data-in "left" "i32" "-17"
    endpin
    pin 4166 data-in "right" "i32" "3"
    endpin
    pin 4167 data-out "value" "i32" ""
    endpin
  endnode
  node 4168 "return"
    pin 4169 exec-in "in" "" ""
    endpin
    pin 4170 data-in "value" "i32" ""
    endpin
  endnode
  edge 4163 4169
  edge 4167 4170
endgraph
graph 4181 function "u64 remainder literals"
  node 4182 "entry"
    pin 4183 exec-out "then" "" ""
    endpin
  endnode
  node 4184 "remainder"
    pin 4185 data-in "left" "u64" "1"
    endpin
    pin 4186 data-in "right" "u64" "0"
    endpin
    pin 4187 data-out "value" "u64" ""
    endpin
  endnode
  node 4188 "return"
    pin 4189 exec-in "in" "" ""
    endpin
    pin 4190 data-in "value" "u64" ""
    endpin
  endnode
  edge 4183 4189
  edge 4187 4190
endgraph
graph 4201 function "i64 negate literals"
  node 4202 "entry"
    pin 4203 exec-out "then" "" ""
    endpin
  endnode
  node 4204 "negate"
    pin 4205 data-in "input" "i64" "-9223372036854775808"
    endpin
    pin 4206 data-out "value" "i64" ""
    endpin
  endnode
  node 4207 "return"
    pin 4208 exec-in "in" "" ""
    endpin
    pin 4209 data-in "value" "i64" ""
    endpin
  endnode
  edge 4203 4208
  edge 4206 4209
endgraph
graph 4221 function "f64 negate literals"
  node 4222 "entry"
    pin 4223 exec-out "then" "" ""
    endpin
  endnode
  node 4224 "negate"
    pin 4225 data-in "input" "f64" "0.0"
    endpin
    pin 4226 data-out "value" "f64" ""
    endpin
  endnode
  node 4227 "return"
    pin 4228 exec-in "in" "" ""
    endpin
    pin 4229 data-in "value" "f64" ""
    endpin
  endnode
  edge 4223 4228
  edge 4226 4229
endgraph
