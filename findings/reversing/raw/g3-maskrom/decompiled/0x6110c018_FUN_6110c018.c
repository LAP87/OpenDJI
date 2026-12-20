/* FUN_6110c018 @ 0x6110c018 */

void FUN_6110c018(int param_1,int param_2)

{
  int *piVar1;
  
  piVar1 = DAT_6110c04c;
  FUN_61101b20(DAT_6110c04c + 4);
  piVar1[0xc] = (int)(piVar1 + 0xb);
  piVar1[0xb] = (int)(piVar1 + 0xb);
  *piVar1 = param_1;
  piVar1[1] = param_2;
  piVar1[2] = 0;
  piVar1[3] = 0;
  if (param_2 == 0) {
    return;
  }
  *(int *)(param_1 + 8) = param_2;
  FUN_6110be30(param_1);
  return;
}

