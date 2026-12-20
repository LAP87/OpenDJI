/* FUN_61105938 @ 0x61105938 */

void FUN_61105938(int param_1,short param_2,uint *param_3)

{
  int iVar1;
  
  if (*(int *)(param_1 + 0xc200) << 0x19 < 0) {
                    /* WARNING: Subroutine does not return */
    FUN_61107094();
  }
  iVar1 = param_2 * 0x10 + 0xc80c;
  do {
  } while (*(int *)(param_1 + iVar1) << 0x15 < 0);
  *(undefined4 *)(param_1 + iVar1) = 0;
  *(uint *)(param_1 + param_2 * 0x10 + 0xc800) = param_3[2];
  *(uint *)(param_1 + param_2 * 0x10 + 0xc804) = param_3[3];
  *(uint *)(param_1 + param_2 * 0x10 + 0xc808) = param_3[4];
  *(uint *)(param_1 + iVar1) = *param_3 | *(uint *)(param_1 + iVar1) & 0xfffffff0;
  if (*param_3 - 7 < 3) {
    *(uint *)(param_1 + iVar1) =
         *(uint *)(param_1 + iVar1) & 0xffff | (uint)(byte)param_3[1] << 0x10;
  }
  if (*(int *)(param_1 + 0xc704) < 0) {
    *(uint *)(param_1 + iVar1) = *(uint *)(param_1 + iVar1) | 0x100;
  }
  *(uint *)(param_1 + iVar1) = *(uint *)(param_1 + iVar1) | 0x400;
  do {
  } while (*(int *)(param_1 + iVar1) << 0x15 < 0);
  return;
}

