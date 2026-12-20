/* FUN_61106724 @ 0x61106724 */

undefined4 * FUN_61106724(int param_1,undefined2 param_2)

{
  bool bVar1;
  undefined4 *puVar2;
  int iVar3;
  uint uVar4;
  int iVar5;
  uint uVar6;
  
  iVar5 = *DAT_611067e8;
  if (param_1 == 1) {
    param_1 = 2;
    bVar1 = true;
  }
  else if (param_1 == 2) {
    bVar1 = false;
  }
  else if (param_1 == 3) {
    bVar1 = true;
  }
  else {
    if (param_1 != 4) {
      return (undefined4 *)0x0;
    }
    bVar1 = false;
    param_1 = 3;
  }
  uVar4 = 1;
  while( true ) {
    uVar6 = uVar4;
    if (bVar1) {
      uVar6 = uVar4 + 0x10;
    }
    uVar6 = 1 << (uVar6 & 0xff);
    if ((uVar6 & *(uint *)(iVar5 + 0x10)) == 0) break;
    uVar4 = uVar4 + 1;
    if (uVar4 == 0x10) {
      return (undefined4 *)0x0;
    }
  }
  puVar2 = (undefined4 *)FUN_611086ec(0x18);
  if (puVar2 != (undefined4 *)0x0) {
    puVar2[3] = 4;
    *(undefined2 *)(puVar2 + 2) = param_2;
    *(char *)(puVar2 + 1) = (char)uVar4;
    *(char *)((int)puVar2 + 5) = (char)param_1;
    *(bool *)((int)puVar2 + 6) = bVar1;
    puVar2[5] = 0x42;
    iVar3 = FUN_6110870c(0x10,0x420);
    puVar2[4] = iVar3;
    if (iVar3 != 0) {
      *puVar2 = *(undefined4 *)(iVar5 + 0xc);
      *(undefined4 **)(iVar5 + 0xc) = puVar2;
      *(uint *)(iVar5 + 0x10) = uVar6 | *(uint *)(iVar5 + 0x10);
      return puVar2;
    }
  }
                    /* WARNING: Subroutine does not return */
  FUN_61107094();
}

