/* FUN_611057ec @ 0x611057ec */

void FUN_611057ec(int param_1,byte *param_2,undefined4 param_3)

{
  byte bVar1;
  int iVar2;
  int iVar3;
  uint uVar4;
  uint uVar5;
  int iVar6;
  int iVar7;
  
  uVar4 = *(uint *)(param_2 + 4) | (uint)*param_2 << 1;
  uVar5 = uVar4 & 0xff;
  if (uVar5 < 8) {
    iVar6 = uVar5 * 0x240 + 8;
    iVar3 = param_1 + iVar6;
    if (iVar3 != 0) {
      iVar7 = param_1;
      FUN_61108834(iVar3,0,0x240,*(uint *)(param_2 + 4),param_1,param_2,param_3);
      iVar2 = *(int *)(param_2 + 0x21c);
      *(byte *)(param_1 + iVar6) = *param_2;
      iVar6 = *(int *)(param_2 + 0x218);
      *(undefined4 *)(iVar3 + 4) = *(undefined4 *)(param_2 + 4);
      *(undefined4 *)(iVar3 + 8) = *(undefined4 *)(param_2 + 8);
      *(undefined2 *)(iVar3 + 0xc) = *(undefined2 *)(param_2 + 0xc);
      *(undefined4 *)(iVar3 + 0x10) = *(undefined4 *)(param_2 + 0x10);
      bVar1 = param_2[0xe];
      *(int *)(iVar3 + 0x21c) = iVar2;
      *(byte *)(iVar3 + 0xe) = bVar1;
      *(int *)(iVar3 + 0x218) = iVar6;
      if (iVar6 != 0) {
        FUN_61108834(iVar6,0,iVar2 << 4,bVar1,iVar7);
        FUN_61100bd8(*(undefined4 *)(iVar3 + 0x218),*(int *)(iVar3 + 0x21c) << 4);
        *(char *)(iVar3 + 0x14) = (char)uVar4;
        *(bool *)(iVar3 + 0x15) = *(int *)(iVar3 + 4) == 1;
        *(undefined4 *)(iVar3 + 0x220) = 0;
        *(undefined4 *)(iVar3 + 0x224) = 0;
        *(undefined1 *)(iVar3 + 0x216) = 0;
        *(undefined4 *)(iVar3 + 0x23c) = 0;
        return;
      }
    }
  }
                    /* WARNING: Subroutine does not return */
  FUN_61107094();
}

