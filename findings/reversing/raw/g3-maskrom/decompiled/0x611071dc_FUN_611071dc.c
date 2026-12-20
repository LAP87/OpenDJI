/* FUN_611071dc @ 0x611071dc */

void FUN_611071dc(int param_1,uint param_2,uint param_3,int param_4)

{
  int iVar1;
  undefined1 uVar2;
  uint extraout_r1;
  uint uVar3;
  uint uVar4;
  uint uVar5;
  undefined *puVar6;
  
  if (param_4 + (uint)CARRY4(param_3,param_2) == 0) {
    puVar6 = PTR_s_0x_08llx__61107294;
  }
  else {
    puVar6 = PTR_s_0x_016llx__61107290;
  }
  uVar4 = param_2;
  for (uVar3 = 0; uVar3 < param_2; uVar3 = uVar3 + 0x10) {
    FUN_61109434(puVar6,uVar4,param_3 + uVar3,param_4 + (uint)CARRY4(param_3,uVar3));
    uVar5 = param_2 - uVar3;
    uVar4 = 0;
    if (0xf < uVar5) {
      uVar5 = 0x10;
    }
    for (; uVar4 < uVar5; uVar4 = uVar4 + 1) {
      FUN_61109434(PTR_s__02hhx_61107298,*(undefined1 *)(uVar4 + param_1 + uVar3));
    }
    for (; uVar4 < 0x10; uVar4 = uVar4 + 1) {
      FUN_61109434(DAT_6110729c);
    }
    FUN_61109434(PTR_s___6110eb4f_0x4c_611072a0);
    for (uVar4 = 0; uVar4 != uVar5; uVar4 = uVar4 + 1) {
      uVar2 = *(undefined1 *)(uVar4 + param_1 + uVar3);
      iVar1 = FUN_61108990(uVar2);
      if (iVar1 == 0) {
        uVar2 = 0x2e;
      }
      FUN_61109434(PTR_DAT_611072a4,uVar2);
    }
    FUN_61109434(PTR_s__61110496_0x1b_611072a8);
    uVar4 = extraout_r1;
  }
  return;
}

