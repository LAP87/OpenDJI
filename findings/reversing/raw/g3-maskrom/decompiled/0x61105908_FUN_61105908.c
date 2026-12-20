/* FUN_61105908 @ 0x61105908 */

void FUN_61105908(undefined4 param_1,int param_2,uint param_3,undefined4 param_4,undefined4 param_5,
                 undefined4 param_6,undefined4 param_7)

{
  undefined4 local_1c;
  undefined4 local_18;
  undefined4 local_14;
  undefined4 local_10;
  undefined4 local_c;
  
  local_18 = param_5;
  local_c = param_6;
  local_10 = param_7;
  if (param_2 == 0) {
    local_14 = 5;
  }
  else {
    local_14 = 1;
  }
  local_1c = param_4;
  FUN_61104840(param_1,(param_3 | param_2 << 1) & 0xff,&local_1c);
  return;
}

