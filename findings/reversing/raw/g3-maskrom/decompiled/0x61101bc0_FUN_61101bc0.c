/* FUN_61101bc0 @ 0x61101bc0 */

undefined4 FUN_61101bc0(int param_1)

{
  undefined4 *puVar1;
  int iVar2;
  undefined4 local_14 [2];
  
  if (*DAT_61101c20 != *(int *)(param_1 + 4)) {
                    /* WARNING: Subroutine does not return */
    FUN_61107094();
  }
  FUN_61101a0a(local_14);
  puVar1 = DAT_61101c2c;
  iVar2 = *(int *)(param_1 + 8) + -1;
  *DAT_61101c2c = 1;
  *(undefined4 *)(param_1 + 4) = 0;
  *(int *)(param_1 + 8) = iVar2;
  if (0 < iVar2) {
    FUN_611021d8(param_1 + 0xc);
  }
  *puVar1 = 0;
  FUN_611019de(local_14[0]);
  return 0;
}

