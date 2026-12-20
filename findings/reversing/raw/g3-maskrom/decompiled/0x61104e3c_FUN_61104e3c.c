/* FUN_61104e3c @ 0x61104e3c */

uint FUN_61104e3c(int param_1,uint *param_2,uint param_3,int *param_4)

{
  bool bVar1;
  uint uVar2;
  int iVar3;
  int iVar4;
  int iVar5;
  int iVar6;
  uint uVar7;
  
  uVar2 = *param_2;
  if ((param_3 < 8) && (iVar5 = param_3 * 0x240 + param_1, iVar5 != -8)) {
    iVar6 = *(int *)(iVar5 + 0x228);
    iVar3 = *(int *)(iVar5 + 0x220);
    if (iVar6 != 0) {
      iVar4 = 0;
      FUN_61100bda(iVar3,iVar6 << 4,param_3,uVar2,param_1,param_2);
      uVar7 = 0;
      bVar1 = false;
      do {
        iVar4 = iVar4 + (*(uint *)(iVar3 + 8) & 0xffffff);
        if (uVar7 == 0) {
          uVar7 = *(uint *)(iVar3 + 8) >> 0x1c;
        }
        if ((((uVar2 & 0xfffff) >> 0xc & 2) != 0) && ((int)(*(uint *)(iVar3 + 0xc) << 0x1f) < 0)) {
          *(uint *)(iVar3 + 0xc) = *(uint *)(iVar3 + 0xc) & 0xfffffffe;
          bVar1 = true;
        }
        iVar6 = iVar6 + -1;
        iVar3 = iVar3 + 0x10;
      } while (iVar6 != 0);
      if (bVar1) {
        FUN_61100bd8(*(undefined4 *)(iVar5 + 0x220),*(int *)(iVar5 + 0x228) << 4);
      }
      *(undefined4 *)(iVar5 + 0x228) = 0;
      *param_4 = iVar4;
      return uVar7;
    }
  }
                    /* WARNING: Subroutine does not return */
  FUN_61107094();
}

