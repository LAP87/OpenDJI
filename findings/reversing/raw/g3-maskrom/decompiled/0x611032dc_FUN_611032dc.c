/* FUN_611032dc @ 0x611032dc */

int FUN_611032dc(undefined4 *param_1,undefined4 param_2,int param_3)

{
  int iVar1;
  int iVar2;
  uint uVar3;
  undefined1 local_1c;
  undefined1 local_1b;
  undefined1 local_1a;
  undefined1 local_19;
  
  iVar1 = FUN_61103270();
  if (iVar1 < 0) {
    return iVar1;
  }
  if (param_3 == 0x20) {
    uVar3 = param_1[5];
  }
  else if (param_3 == 0x52) {
    uVar3 = param_1[6];
  }
  else {
    if (param_3 != 0xd8) {
      FUN_611070e8(0xffffffff,DAT_6110336c,DAT_61103370,param_3);
      return -1;
    }
    uVar3 = param_1[7];
  }
  local_1b = (undefined1)((uint)param_2 >> 0x10);
  local_1a = (undefined1)((uint)param_2 >> 8);
  local_1c = (undefined1)param_3;
  local_19 = (undefined1)param_2;
  iVar1 = FUN_61103240(*param_1,&local_1c,4,0,0,1);
  uVar3 = uVar3 / 10;
  while( true ) {
    if (uVar3 == 0) {
      return -1;
    }
    iVar2 = FUN_61103252(param_1);
    if (iVar2 == 0) break;
    FUN_611025de(10);
    uVar3 = uVar3 - 1;
  }
  if ((int)(uVar3 - 1) < 1) {
    return -1;
  }
  return iVar1;
}

