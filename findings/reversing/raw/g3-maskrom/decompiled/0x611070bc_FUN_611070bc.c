/* FUN_611070bc @ 0x611070bc */

void FUN_611070bc(undefined4 param_1)

{
  undefined4 uVar1;
  
  switch(param_1) {
  case 0:
  case 1:
    uVar1 = DAT_611070e0;
    break;
  case 2:
    uVar1 = DAT_611070e4;
    break;
  case 0xffffffff:
    uVar1 = DAT_611070dc;
    break;
  default:
    return;
  }
  FUN_61109434(uVar1);
  return;
}

