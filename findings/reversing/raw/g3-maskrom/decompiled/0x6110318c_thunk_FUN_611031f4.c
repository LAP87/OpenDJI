/* thunk_FUN_611031f4 @ 0x6110318c */

void thunk_FUN_611031f4(void)

{
  undefined4 *puVar1;
  
  puVar1 = DAT_61103230;
  FUN_61108834(DAT_61103230,0,0x1c);
  *puVar1 = DAT_61103234;
  puVar1[3] = DAT_61103238;
  puVar1[2] = DAT_6110323c;
  FUN_61103170(puVar1);
  (**(code **)puVar1[2])(puVar1);
  (**(code **)(puVar1[2] + 4))(puVar1);
  (**(code **)(puVar1[2] + 8))(puVar1);
  return;
}

