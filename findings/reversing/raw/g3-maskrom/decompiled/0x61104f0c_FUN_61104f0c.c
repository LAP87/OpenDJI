/* FUN_61104f0c @ 0x61104f0c */

undefined4 FUN_61104f0c(void)

{
  byte bVar1;
  undefined4 *puVar2;
  int iVar3;
  undefined4 uVar4;
  int iVar5;
  undefined4 uVar6;
  undefined2 uVar7;
  uint uVar8;
  undefined4 uVar9;
  code *pcVar10;
  int iVar11;
  uint uVar12;
  undefined4 *puVar13;
  int iVar14;
  uint uVar15;
  uint uVar16;
  int local_4c;
  uint local_48 [9];
  
  local_48[0] = 0;
  local_48[1] = 0;
  local_48[2] = 0;
  iVar11 = *DAT_611051b8;
  FUN_61105cd4(iVar11);
  FUN_6110482c(&local_4c);
  puVar2 = DAT_611051bc;
  *DAT_611051bc = 1;
  puVar13 = (undefined4 *)(iVar11 + 0x1214);
  do {
    iVar3 = FUN_61105bf8(iVar11,local_48);
    if (iVar3 == 0) {
      *puVar2 = 0;
      if (local_4c << 0x1f < 0) {
        enableIRQinterrupts();
      }
      FUN_61105ce4(iVar11);
      return 1;
    }
    if (-1 < (int)(local_48[0] << 0x1f)) {
      uVar12 = (local_48[0] & 0x3f) >> 1;
      uVar8 = local_48[0] >> 6;
      bVar1 = (byte)(local_48[0] >> 0x10);
      uVar6 = DAT_611056c0;
      if (uVar12 < 2) {
        uVar6 = DAT_611054b4;
        switch(*puVar13) {
        case 1:
          uVar16 = uVar8 & 0xf;
          iVar14 = uVar12 * 0x240 + iVar11;
          if (uVar16 == 3) {
LAB_611054e6:
            FUN_61105acc(iVar11,uVar12);
            uVar6 = 7;
LAB_611054f0:
            *puVar13 = uVar6;
          }
          else if (uVar16 == 7) {
            if ((local_48[0] & 0xfffffff) >> 0x18 == 6) {
              if (*(int *)(iVar14 + 0x244) != 2) goto switchD_61104f84_default;
              uVar16 = local_48[0] & 0xf000;
joined_r0x61105460:
              if (uVar16 != 0) {
switchD_61104f84_default:
                    /* WARNING: Subroutine does not return */
                FUN_61107094();
              }
              *(undefined4 *)(iVar14 + 0x244) = 3;
              *(byte *)(iVar14 + 0x21e) = bVar1 & 0x7f;
            }
          }
          else {
            if (uVar16 != 1) {
              uVar6 = DAT_611051ec;
              uVar4 = DAT_611051f0;
              goto LAB_6110566c;
            }
            local_48[3] = 0;
            if ((uVar12 != 0) || (*(int *)(iVar14 + 0x244) != 3)) goto switchD_61104f84_default;
            *(undefined4 *)(iVar14 + 0x244) = 1;
            iVar14 = FUN_61104e3c(iVar11,local_48,0,local_48 + 3);
            if ((iVar14 != 0) || (local_48[3] != 0)) goto LAB_61105510;
            uVar6 = *(undefined4 *)(iVar11 + 0x1218);
            FUN_61100bda(uVar6,8);
            iVar14 = (**(code **)(iVar11 + 0x1228))(*(undefined4 *)(iVar11 + 0x1224),uVar6);
            if (iVar14 != 2) {
              if (iVar14 == 3) goto LAB_6110534e;
              goto LAB_611054e6;
            }
            *puVar13 = 3;
          }
          break;
        case 2:
          uVar15 = uVar8 & 0xf;
          iVar14 = uVar12 * 0x240 + iVar11;
          uVar16 = (local_48[0] & 0xfffff) >> 0xc;
          if (uVar15 == 3) {
            if ((uVar16 & 3) != 1) goto switchD_61104f84_default;
            if (1 < *(int *)(iVar14 + 0x244) - 2U) {
              uVar12 = uVar12 ^ 1;
              FUN_61105a2c(iVar11,uVar12);
              goto LAB_611054e6;
            }
          }
          else {
            if (uVar15 != 7) {
              if (uVar15 != 1) {
                uVar4 = DAT_611054b8;
                goto LAB_6110566c;
              }
              if (*(int *)(iVar14 + 0x244) != 3) goto switchD_61104f84_default;
              *(undefined4 *)(iVar14 + 0x244) = 1;
              FUN_61104e3c(iVar11,local_48,uVar12,local_48 + 3);
              uVar6 = 4;
              goto LAB_611054f0;
            }
            if ((local_48[0] & 0xfffffff) >> 0x18 == 6) {
              if (*(int *)(iVar14 + 0x244) != 2) goto switchD_61104f84_default;
              uVar16 = uVar16 & 0xf;
              goto joined_r0x61105460;
            }
          }
          break;
        case 3:
          uVar16 = uVar8 & 0xf;
          if (uVar16 == 3) {
            uVar8 = (local_48[0] & 0x3fff) >> 0xc;
            if (uVar8 == 1) goto LAB_611054e6;
            if ((uVar8 != 2) || (uVar12 != 1)) goto switchD_61104f84_default;
            local_48[7] = 0;
            local_48[6] = 0;
            local_48[3] = 0;
            local_48[4] = 0;
            local_48[5] = uVar16;
            FUN_61104840(iVar11,1,local_48 + 3);
            uVar6 = 5;
            goto LAB_611054f0;
          }
          if (uVar16 != 7) {
            uVar4 = DAT_611054bc;
LAB_6110566c:
            uVar9 = *(undefined4 *)(DAT_611056e0 + (uVar8 & 0xf) * 4);
LAB_611055b6:
            FUN_611070e8(0xffffffff,uVar6,uVar4,uVar9);
            FUN_611046f8(local_48);
            FUN_6110455c(iVar11);
          }
          break;
        case 4:
          if ((uVar8 & 0xf) == 3) {
            uVar8 = (local_48[0] & 0x3fff) >> 0xc;
            if (uVar8 == 1) {
              if (1 < *(int *)(uVar12 * 0x240 + iVar11 + 0x244) - 2U) goto LAB_611054e6;
              local_48[7] = 0;
              local_48[6] = 0;
              local_48[3] = 0;
              local_48[4] = 0;
              local_48[5] = 5;
              FUN_61104840(iVar11,uVar12,local_48 + 3);
LAB_6110534e:
              uVar6 = 2;
            }
            else {
              if (uVar8 != 2) goto switchD_61104f84_default;
              local_48[7] = 0;
              local_48[6] = 0;
              local_48[3] = 0;
              local_48[4] = 0;
              local_48[5] = 4;
              FUN_61104840(iVar11,uVar12,local_48 + 3);
              uVar6 = 6;
            }
            goto LAB_611054f0;
          }
          if ((uVar8 & 0xf) != 7) {
            uVar4 = DAT_611054c8;
            goto LAB_6110566c;
          }
          break;
        case 5:
          iVar14 = uVar12 * 0x240 + iVar11;
          if ((uVar8 & 0xf) == 1) {
            if ((uVar12 != 1) || (*(int *)(iVar14 + 0x244) != 3)) goto switchD_61104f84_default;
            *(undefined4 *)(iVar14 + 0x244) = 1;
            FUN_61104e3c(iVar11,local_48,1,local_48 + 3);
LAB_61105510:
            FUN_61104b30(iVar11);
          }
          else {
            if ((uVar8 & 0xf) != 7) {
              uVar4 = DAT_611054cc;
              goto LAB_6110566c;
            }
            if ((local_48[0] & 0xfffffff) >> 0x18 == 6) {
              iVar5 = *(int *)(iVar14 + 0x244);
joined_r0x6110544a:
              if (iVar5 != 2) goto switchD_61104f84_default;
              uVar16 = local_48[0] & 0xf000;
              goto joined_r0x61105460;
            }
          }
          break;
        case 6:
          iVar14 = uVar12 * 0x240 + iVar11;
          if ((uVar8 & 0xf) == 1) {
            if (*(int *)(iVar14 + 0x244) != 3) goto switchD_61104f84_default;
            *(undefined4 *)(iVar14 + 0x244) = 1;
            iVar14 = FUN_61104e3c(iVar11,local_48,uVar12,local_48 + 3);
            if ((iVar14 == 0) && (local_48[3] == 0)) goto LAB_61105510;
            goto LAB_611054e6;
          }
          if ((uVar8 & 0xf) != 7) {
            uVar6 = DAT_611056c0;
            uVar4 = DAT_611056c4;
            goto LAB_6110566c;
          }
          if ((local_48[0] & 0xfffffff) >> 0x18 == 6) {
            iVar5 = *(int *)(iVar14 + 0x244);
            goto joined_r0x6110544a;
          }
          break;
        case 7:
          if ((uVar8 & 0xf) == 7) {
            uVar8 = (local_48[0] & 0xfffffff) >> 0x18;
            if (uVar8 == 4) goto LAB_61105510;
            if (uVar8 == 8) {
              iVar14 = uVar12 * 0x240 + iVar11;
              *(undefined4 *)(iVar14 + 0x244) = 1;
              *(undefined1 *)(iVar14 + 0x21e) = 0;
            }
          }
          break;
        default:
          FUN_611070e8(0xffffffff,DAT_611056c8);
          FUN_611046f8(local_48);
          FUN_6110455c(iVar11);
          goto switchD_61104f84_default;
        }
      }
      else {
        if ((7 < uVar12) || (iVar14 = uVar12 * 0x240 + iVar11, iVar14 == -8))
        goto switchD_61104f84_default;
        iVar5 = *(int *)(iVar14 + 0x244);
        if (iVar5 == 2) {
          if ((uVar8 & 0xf) != 7) {
            uVar4 = DAT_611056e8;
            goto LAB_6110566c;
          }
          if ((local_48[0] & 0xfffffff) >> 0x18 == 6) {
            if ((local_48[0] & 0xf000) == 0) {
              *(undefined4 *)(iVar14 + 0x244) = 3;
              *(byte *)(iVar14 + 0x21e) = bVar1 & 0x7f;
            }
            else {
LAB_6110561a:
              pcVar10 = *(code **)(iVar14 + 0x240);
              if (pcVar10 != (code *)0x0) {
                uVar4 = *(undefined4 *)(iVar14 + 0x23c);
                iVar14 = 0;
                uVar6 = 0xffffffff;
LAB_61105658:
                (*pcVar10)(uVar4,iVar14,uVar6);
              }
LAB_6110565a:
              FUN_61104684(iVar11,uVar12);
            }
          }
        }
        else if (iVar5 == 3) {
          uVar16 = uVar8 & 0xf;
          if (uVar16 != 3) {
            if (uVar16 != 7) {
              if (uVar16 == 1) {
                iVar5 = FUN_61104e3c(iVar11,local_48,uVar12,local_48 + 3);
                pcVar10 = *(code **)(iVar14 + 0x240);
                if (pcVar10 != (code *)0x0) {
                  uVar4 = *(undefined4 *)(iVar14 + 0x23c);
                  iVar14 = *(int *)(iVar14 + 0x22c) - local_48[3];
                  uVar6 = 0;
                  if (iVar5 != 0) {
                    uVar6 = 0xffffffff;
                  }
                  goto LAB_61105658;
                }
                goto LAB_6110565a;
              }
              uVar4 = DAT_611056ec;
              goto LAB_6110566c;
            }
            if ((local_48[0] & 0xfffffff) >> 0x18 == 8) goto LAB_6110561a;
          }
        }
        else {
          if (iVar5 != 1) {
            FUN_611070e8(0xffffffff,DAT_611056f0);
            FUN_611046f8(local_48);
            FUN_6110455c(iVar11);
            goto switchD_61104f84_default;
          }
          uVar8 = uVar8 & 0xf;
          if ((uVar8 != 3) && (uVar8 != 7)) {
            uVar9 = *(undefined4 *)(DAT_611056e0 + uVar8 * 4);
            uVar4 = DAT_611056e4;
            goto LAB_611055b6;
          }
        }
      }
      goto switchD_61104f5c_caseD_3;
    }
    uVar8 = (local_48[0] & 0xfff) >> 8;
    switch(uVar8) {
    case 0:
      pcVar10 = *(code **)(iVar11 + 0x1220);
      if (pcVar10 == (code *)0x0) break;
      uVar4 = *(undefined4 *)(iVar11 + 0x121c);
      uVar6 = 5;
      goto LAB_61105046;
    case 1:
      FUN_61105b94(iVar11,0);
      iVar14 = iVar11 + 0x488;
      do {
        if (iVar14 == 0) goto switchD_61104f84_default;
        if (*(int *)(iVar14 + 0x23c) - 2U < 2) {
          FUN_61105a2c(iVar11,*(undefined1 *)(iVar14 + 0x14));
        }
        iVar14 = iVar14 + 0x240;
      } while (iVar14 != iVar11 + 0x1208);
      pcVar10 = *(code **)(iVar11 + 0x1220);
      if (pcVar10 != (code *)0x0) {
        uVar4 = *(undefined4 *)(iVar11 + 0x121c);
        uVar6 = 0;
        goto LAB_61105046;
      }
      break;
    case 2:
      uVar6 = FUN_61105d4e(iVar11);
      switch(uVar6) {
      case 0:
        uVar6 = 3;
        goto LAB_61104fb2;
      case 1:
      case 3:
        uVar6 = 2;
LAB_61104fb2:
        uVar7 = 0x40;
        break;
      case 2:
        uVar6 = 1;
        uVar7 = 8;
        break;
      case 4:
        uVar6 = 4;
        uVar7 = 0x200;
        break;
      default:
        goto switchD_61104f84_default;
      }
      *(undefined2 *)(iVar11 + 0x14) = uVar7;
      *(undefined2 *)(iVar11 + 0x254) = uVar7;
      FUN_61105a76(iVar11,0,2);
      FUN_61105a76(iVar11,1,2);
      pcVar10 = *(code **)(iVar11 + 0x1220);
      if (pcVar10 != (code *)0x0) {
        uVar4 = *(undefined4 *)(iVar11 + 0x121c);
LAB_61105046:
        (*pcVar10)(uVar4,uVar6);
      }
      break;
    case 3:
    case 4:
    case 5:
    case 6:
    case 7:
    case 9:
    case 10:
    case 0xb:
    case 0xc:
      break;
    default:
      FUN_611070e8(0xffffffff,DAT_611051d0,*(undefined4 *)(DAT_611051d4 + uVar8 * 4),
                   *(undefined4 *)(DAT_611051d8 + *(int *)(iVar11 + 0x1214) * 4));
      FUN_6110455c(iVar11);
      goto switchD_61104f84_default;
    }
switchD_61104f5c_caseD_3:
    FUN_61105cf4(iVar11,iVar3);
  } while( true );
}

