/* FUN_611017fc @ 0x611017fc */

void FUN_611017fc(void)

{
  undefined4 *puVar1;
  int iVar2;
  uint uVar3;
  
  *DAT_61101840 = 2;
  puVar1 = DAT_61101848;
  do {
  } while (-1 < *DAT_61101844 << 0x1e);
  *DAT_61101848 = 2;
  puVar1[1] = 2;
  do {
  } while (-1 < (int)(puVar1[2] << 0x1e));
  iVar2 = FUN_6110018c();
  if (iVar2 == 0) {
    uVar3 = 8;
  }
  else {
    uVar3 = (*DAT_6110184c & 0xffff) >> 0xc;
  }
  *DAT_61101850 = *DAT_61101850 & 0xfff0ffff | uVar3 << 0x10;
  return;
}

