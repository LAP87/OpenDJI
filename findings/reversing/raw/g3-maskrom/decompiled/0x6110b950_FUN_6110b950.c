/* FUN_6110b950 @ 0x6110b950 */

undefined4 FUN_6110b950(void)

{
  int iVar1;
  int iVar2;
  undefined *puVar3;
  undefined4 in_r3;
  int iVar4;
  
  if (*DAT_6110b9e8 == 1) {
    return 0;
  }
  *DAT_6110b9e8 = 1;
  iVar1 = FUN_6110b6a0(0x80000);
  if (iVar1 == 0) {
    return 0;
  }
  FUN_611070e8(0xffffffff,PTR_s_Boot__GPT1_read_failed__6110b9ec);
  iVar1 = FUN_6110b6a0(0x90000);
  if (iVar1 != 0) {
    FUN_611070e8(0xffffffff,PTR_s_Boot__GPT2_read_failed__6110b9f0);
    return 1;
  }
  iVar4 = *DAT_6110b9f4 * 0x80 + 0x100;
  iVar1 = FUN_6110870c(0x20,iVar4);
  if (iVar1 == 0) {
    FUN_611070e8(0xffffffff,PTR_s_Failed_to_Allocate_memory_to_syn_6110b9f8);
    return 0;
  }
  iVar2 = FUN_611034b0(iVar1,iVar4,0x90000,0,in_r3);
  if (iVar2 == 0) {
    iVar4 = FUN_611035d0(iVar1,iVar4,0x80000,0);
    if (iVar4 == 0) goto LAB_6110b9de;
    puVar3 = PTR_s_failed_to_sync_to_primary_gpt_6110ba00;
  }
  else {
    puVar3 = PTR_s_spi_read_gpt2_failed__6110b9fc;
  }
  FUN_611070e8(0xffffffff,puVar3);
LAB_6110b9de:
  thunk_FUN_6110c008(iVar1);
  return 0;
}

