/* FUN_61104d8c @ 0x61104d8c */

undefined4 * FUN_61104d8c(undefined4 *param_1,undefined4 param_2)

{
  ushort uVar1;
  int *piVar2;
  undefined4 *puVar3;
  int iVar4;
  undefined4 uVar5;
  undefined4 *puVar6;
  
  puVar6 = param_1;
  puVar3 = (undefined4 *)FUN_611086ec(0x122c);
  if (puVar3 != (undefined4 *)0x0) {
    FUN_61108834(puVar3,0,0x122c);
    *puVar3 = *param_1;
    puVar3[0x482] = param_1[1];
    uVar1 = *(ushort *)(param_1 + 2);
    *(ushort *)(puVar3 + 0x483) = uVar1;
    *(ushort *)((int)puVar3 + 0x120e) = (uVar1 >> 2) - 1;
    puVar3[0x487] = param_1[3];
    uVar5 = param_1[4];
    *(undefined2 *)(puVar3 + 0x484) = 0;
    puVar3[0x488] = uVar5;
    iVar4 = FUN_6110870c(0x20,0x20,0,uVar5,puVar6,param_2);
    puVar3[0x486] = iVar4;
    if (iVar4 != 0) {
      puVar3[0x489] = param_1[5];
      puVar3[0x48a] = param_1[6];
      uVar5 = FUN_61105d44(puVar3);
      piVar2 = DAT_61104e34;
      puVar3[1] = uVar5;
      uVar5 = DAT_61104e38;
      *piVar2 = (int)puVar3;
      FUN_61101380(0x18,uVar5,puVar3);
      FUN_61104b70();
      return puVar3;
    }
  }
                    /* WARNING: Subroutine does not return */
  FUN_61107094();
}

