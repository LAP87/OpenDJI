/* FUN_611043ec @ 0x611043ec */

undefined4 FUN_611043ec(int *param_1,int param_2)

{
  int iVar1;
  int iVar2;
  int iVar3;
  int iVar4;
  int iVar5;
  
  iVar4 = DAT_61104488 + param_2 * 0x14;
  iVar3 = param_1[1];
  iVar2 = (int)((iVar3 / 1000) * (uint)*(ushort *)(DAT_61104488 + param_2 * 0x14)) / DAT_6110448c;
  iVar1 = (iVar3 / (int)(uint)*(ushort *)(iVar4 + 0xc)) / 1000 - iVar2;
  iVar5 = (int)((iVar3 / 1000) * (uint)*(ushort *)(iVar4 + 6)) / DAT_6110448c;
  if (iVar3 < *(int *)(iVar4 + 0x10)) {
    return 0xffffffff;
  }
  if (param_2 == 4) {
    if ((iVar1 < 3) || (iVar2 < 5)) {
      return 0xfffffffe;
    }
    *(int *)(*param_1 + 0x18) = iVar2;
    iVar2 = *param_1;
LAB_6110446e:
    *(int *)(iVar2 + 0x14) = iVar1;
  }
  else {
    if (iVar1 < 5) {
      return 0xfffffffe;
    }
    if (iVar2 < 6) {
      return 0xfffffffe;
    }
    iVar3 = *param_1;
    switch(param_2) {
    case 0:
      *(int *)(iVar3 + 0x18) = iVar2;
      iVar2 = *param_1;
      iVar1 = iVar1 + -4;
      goto LAB_6110446e;
    case 1:
    case 2:
      *(int *)(iVar3 + 0x20) = iVar2;
      *(int *)(*param_1 + 0x1c) = iVar1;
      break;
    case 3:
      *(int *)(iVar3 + 0x28) = iVar2;
      *(int *)(*param_1 + 0x24) = iVar1 + -4;
    }
  }
  *(int *)(*param_1 + 0x7c) = iVar5;
  *(char *)((int)param_1 + 0xd) = (char)param_2;
  return 0;
}

