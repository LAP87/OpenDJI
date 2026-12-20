/* FUN_611044a8 @ 0x611044a8 */

int * FUN_611044a8(undefined4 param_1,int param_2,uint param_3,undefined4 param_4,undefined4 param_5
                  ,int param_6)

{
  undefined1 uVar1;
  int *piVar2;
  int iVar3;
  uint uVar4;
  
  piVar2 = (int *)FUN_611043c8();
  if (piVar2 != (int *)0x0) {
    if (piVar2[4] << 0x1b < 0) {
      uVar4 = 0;
      *(undefined4 *)(*piVar2 + 0x6c) = 0;
    }
    else {
      if (param_2 == 0) {
        return (int *)0x0;
      }
      uVar4 = piVar2[4] | 0x10;
      piVar2[1] = param_2;
      piVar2[4] = uVar4;
    }
    if (param_3 < 4) {
      uVar4 = (uint)*(char *)(DAT_61104538 + param_3);
    }
    if (3 < param_3) {
      uVar4 = 0;
    }
    *(uint *)*piVar2 = uVar4 << 1 | 0xce1;
    iVar3 = FUN_611043ec(piVar2,param_3);
    if (iVar3 == 0) {
      uVar1 = FUN_61104490(piVar2);
      *(undefined1 *)((int)piVar2 + 0xb) = uVar1;
      uVar1 = FUN_6110449c(piVar2);
      *(undefined1 *)(piVar2 + 3) = uVar1;
      *(undefined4 *)(*piVar2 + 0x38) = param_5;
      *(undefined4 *)(*piVar2 + 0x3c) = param_4;
      FUN_61100140(piVar2);
      if (param_6 == 0) {
        piVar2[4] = piVar2[4] & 0xffffff7f;
        *(undefined4 *)(*piVar2 + 0x30) = 0;
      }
      return piVar2;
    }
  }
  return (int *)0x0;
}

