/* FUN_6110b4ac @ 0x6110b4ac */

void FUN_6110b4ac(uint param_1,undefined4 param_2,undefined4 param_3)

{
  uint local_38 [3];
  undefined1 local_2c;
  undefined4 local_1c;
  
  FUN_61108834(local_38,0,0x20);
  if (param_1 == DAT_6110b548) {
    local_38[1] = 0xc00;
    local_2c = 2;
    local_38[2] = 0x20;
  }
  else if (param_1 < DAT_6110b548) {
    if (((param_1 == DAT_6110b54c) || (param_1 == DAT_6110b550)) ||
       (param_1 == DAT_6110b550 - 0x900)) {
      local_38[1] = 0x80;
      local_2c = 1;
      local_38[2] = 8;
    }
  }
  else {
    if (param_1 != DAT_6110b554) {
      if (param_1 < DAT_6110b554) {
        if (param_1 != DAT_6110b554 - 0xf2) goto LAB_6110b53a;
      }
      else if (param_1 != DAT_6110b558) {
        if (param_1 == DAT_6110b55c) {
          local_38[1] = 0xc00;
          local_2c = 2;
          local_38[2] = 0x21;
        }
        goto LAB_6110b53a;
      }
    }
    local_38[1] = 0x80;
    local_2c = 1;
    local_38[2] = 9;
  }
LAB_6110b53a:
  local_38[0] = param_1;
  local_1c = param_3;
  FUN_6110b2e4(local_38,param_2);
  return;
}

