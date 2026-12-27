"""Melee motion states for the native fighter kind and the displayed post-frame sample."""
from __future__ import annotations

from dataclasses import dataclass
import math

# Motion-state indices shared by every fighter in the native Melee build.
COMMON_STATES = """
DeadDown DeadLeft DeadRight DeadUp DeadUpStar DeadUpStarIce DeadUpFall DeadUpFallHitCamera
DeadUpFallHitCameraFlat DeadUpFallIce DeadUpFallHitCameraIce Sleep Rebirth RebirthWait Wait
WalkSlow WalkMiddle WalkFast Turn TurnRun Dash Run RunDirect RunBrake KneeBend JumpF JumpB
JumpAerialF JumpAerialB Fall FallF FallB FallAerial FallAerialF FallAerialB FallSpecial
FallSpecialF FallSpecialB DamageFall Squat SquatWait SquatRv Landing LandingFallSpecial
Attack11 Attack12 Attack13 Attack100Start Attack100Loop Attack100End AttackDash AttackS3Hi
AttackS3HiS AttackS3S AttackS3LwS AttackS3Lw AttackHi3 AttackLw3 AttackS4Hi AttackS4HiS
AttackS4S AttackS4LwS AttackS4Lw AttackHi4 AttackLw4 AttackAirN AttackAirF AttackAirB
AttackAirHi AttackAirLw LandingAirN LandingAirF LandingAirB LandingAirHi LandingAirLw DamageHi1
DamageHi2 DamageHi3 DamageN1 DamageN2 DamageN3 DamageLw1 DamageLw2 DamageLw3 DamageAir1
DamageAir2 DamageAir3 DamageFlyHi DamageFlyN DamageFlyLw DamageFlyTop DamageFlyRoll LightGet
HeavyGet LightThrowF LightThrowB LightThrowHi LightThrowLw LightThrowDash LightThrowDrop
LightThrowAirF LightThrowAirB LightThrowAirHi LightThrowAirLw HeavyThrowF HeavyThrowB
HeavyThrowHi HeavyThrowLw LightThrowF4 LightThrowB4 LightThrowHi4 LightThrowLw4 LightThrowAirF4
LightThrowAirB4 LightThrowAirHi4 LightThrowAirLw4 HeavyThrowF4 HeavyThrowB4 HeavyThrowHi4
HeavyThrowLw4 SwordSwing1 SwordSwing3 SwordSwing4 SwordSwingDash BatSwing1 BatSwing3 BatSwing4
BatSwingDash ParasolSwing1 ParasolSwing3 ParasolSwing4 ParasolSwingDash HarisenSwing1
HarisenSwing3 HarisenSwing4 HarisenSwingDash StarRodSwing1 StarRodSwing3 StarRodSwing4
StarRodSwingDash LipstickSwing1 LipstickSwing3 LipstickSwing4 LipstickSwingDash ItemParasolOpen
ItemParasolFall ItemParasolFallSpecial ItemParasolDamageFall LGunShoot LGunShootAir
LGunShootEmpty LGunShootAirEmpty FireFlowerShoot FireFlowerShootAir ItemScrew ItemScrewAir
DamageScrew DamageScrewAir ItemScopeStart ItemScopeRapid ItemScopeFire ItemScopeEnd
ItemScopeAirStart ItemScopeAirRapid ItemScopeAirFire ItemScopeAirEnd ItemScopeStartEmpty
ItemScopeRapidEmpty ItemScopeFireEmpty ItemScopeEndEmpty ItemScopeAirStartEmpty
ItemScopeAirRapidEmpty ItemScopeAirFireEmpty ItemScopeAirEndEmpty LiftWait LiftWalk1 LiftWalk2
LiftTurn GuardOn Guard GuardOff GuardSetOff GuardReflect DownBoundU DownWaitU DownDamageU
DownStandU DownAttackU DownFowardU DownBackU DownSpotU DownBoundD DownWaitD DownDamageD
DownStandD DownAttackD DownFowardD DownBackD DownSpotD Passive PassiveStandF PassiveStandB
PassiveWall PassiveWallJump PassiveCeil ShieldBreakFly ShieldBreakFall ShieldBreakDownU
ShieldBreakDownD ShieldBreakStandU ShieldBreakStandD Furafura Catch CatchPull CatchDash
CatchDashPull CatchWait CatchAttack CatchCut ThrowF ThrowB ThrowHi ThrowLw CapturePulledHi
CaptureWaitHi CaptureDamageHi CapturePulledLw CaptureWaitLw CaptureDamageLw CaptureCut
CaptureJump CaptureNeck CaptureFoot EscapeF EscapeB EscapeN EscapeAir ReboundStop Rebound
ThrownF ThrownB ThrownHi ThrownLw ThrownlwWomen Pass Ottotto OttottoWait FlyReflectWall
FlyReflectCeil StopWall StopCeil MissFoot CliffCatch CliffWait CliffClimbSlow CliffClimbQuick
CliffAttackSlow CliffAttackQuick CliffEscapeSlow CliffEscapeQuick CliffJumpSlow1 CliffJumpSlow2
CliffJumpQuick1 CliffJumpQuick2 AppealSR AppealSL ShoulderedWait ShoulderedWalkSlow
ShoulderedWalkMiddle ShoulderedWalkFast ShoulderedTurn ThrownFF ThrownFB ThrownFHi ThrownFLw
CaptureCaptain CaptureYoshi YoshiEgg CaptureKoopa CaptureDamageKoopa CaptureWaitKoopa
ThrownKoopaF ThrownKoopaB CaptureKoopaAir CaptureDamageKoopaAir CaptureWaitKoopaAir
ThrownKoopaAirF ThrownKoopaAirB CaptureKirby CaptureWaitKirby ThrownKirbyStar ThrownCopyStar
ThrownKirby BarrelWait Bury BuryWait BuryJump DamageSong DamageSongWait DamageSongRv DamageBind
CaptureMewtwo CaptureMewtwoAir ThrownMewtwo ThrownMewtwoAir WarpStarJump WarpStarFall
HammerWait HammerWalk HammerTurn HammerKneeBend HammerFall HammerJump HammerLanding
KinokoGiantStart KinokoGiantStartAir KinokoGiantEnd KinokoGiantEndAir KinokoSmallStart
KinokoSmallStartAir KinokoSmallEnd KinokoSmallEndAir Entry EntryStart EntryEnd DamageIce
DamageIceJump CaptureMasterHand CaptureDamageMasterHand CaptureWaitMasterHand ThrownMasterHand
CaptureKirbyYoshi KirbyYoshiEgg CaptureLeadead CaptureLikelike DownReflect CaptureCrazyHand
CaptureDamageCrazyHand CaptureWaitCrazyHand ThrownCrazyHand Barrel
""".split()  # noqa: SIM905 - preserve the native numeric ordering compactly

# FighterKind from ft/forward.h, distinct from Slippi character-select IDs.
FIGHTER_KINDS = (
    'Mario', 'Fox', 'Captain Falcon', 'Donkey Kong', 'Kirby', 'Bowser', 'Link', 'Sheik',
    'Ness', 'Peach', 'Popo', 'Nana', 'Pikachu', 'Samus', 'Yoshi', 'Jigglypuff', 'Mewtwo',
    'Luigi', 'Marth', 'Zelda', 'Young Link', 'Dr. Mario', 'Falco', 'Pichu', 'Mr. Game & Watch',
    'Ganondorf', 'Roy', 'Master Hand', 'Crazy Hand', 'Wireframe', 'Wireframe', 'Giga Bowser',
    'Sandbag',
)

# Character action tables in src/melee/ft/chara/*/*_Init.c start at ftCo_MS_Count.
SPECIAL_STATES = {
    'Mario': """
AppealSR AppealSL SpecialN SpecialAirN SpecialS SpecialAirS SpecialHi SpecialAirHi
SpecialLw SpecialAirLw
""".split(),
    'Fox': """
SpecialNStart SpecialNLoop SpecialNEnd SpecialAirNStart SpecialAirNLoop SpecialAirNEnd
SpecialSStart SpecialS SpecialSEnd SpecialAirSStart SpecialAirS SpecialAirSEnd
SpecialHiHold SpecialHiHoldAir SpecialHi SpecialAirHi SpecialHiLanding SpecialHiFall
SpecialHiBound SpecialLwStart SpecialLwLoop SpecialLwHit SpecialLwEnd SpecialLwTurn
SpecialAirLwStart SpecialAirLwLoop SpecialAirLwHit SpecialAirLwEnd SpecialAirLwTurn
AppealSStartR AppealSStartL AppealSR AppealSL AppealSEndR AppealSEndL
""".split(),
    'Captain Falcon': """
SwordSwing4 BatSwing4 ParasolSwing4 HarisenSwing4 StarRodSwing4 LipstickSwing4 SpecialN
SpecialAirN SpecialSStart SpecialS SpecialAirSStart SpecialAirS SpecialHi SpecialAirHi
SpecialHiCatch SpecialHiThrow SpecialLw SpecialLwEnd SpecialAirLw SpecialAirLwEnd
SpecialAirLwEndAir SpecialLwEndAir SpecialHiThrow1
""".split(),
    'Donkey Kong': """
HeavyWait HeavyWalkSlow HeavyWalkMiddle HeavyWalkFast HeavyTurn HeavyKneebend HeavyFall
HeavyJump HeavyLanding HeavyWait2 ThrowFWait0 ThrowFWalkSlow ThrowFWalkMiddle
ThrowFWalkFast ThrowFTurn ThrowFKneebend ThrowFFall ThrowFJump ThrowFLanding ThrowFWait2
ThrowFF ThrowFB ThrowFHi ThrowFLw ThrowAirFF ThrowAirFB ThrowAirFHi ThrowAirFLw
SpecialNStart SpecialNLoop SpecialNCancel SpecialN SpecialNFull SpecialAirNStart
SpecialAirNLoop SpecialAirNCancel SpecialAirN SpecialAirNFull SpecialS SpecialAirS
SpecialHi SpecialAirHi SpecialLwStart SpecialLwLoop SpecialLwEnd0 SpecialLwEnd1
""".split(),
    'Kirby': """
JumpAerialF1 JumpAerialF2 JumpAerialF3 JumpAerialF4 JumpAerialF5 JumpAerialF1Met
JumpAerialF2Met JumpAerialF3Met JumpAerialF4Met JumpAerialF5Met AttackDash AttackDashAir
SpecialN SpecialNLoop SpecialNEnd SpecialNCapture0 SpecialNCapture1 Eat EatWait EatWalkSlow
EatWalkMiddle EatWalkFast EatTurn EatJump1 EatJump2 EatLanding SpecialNDrink0
SpecialNDrink1 SpecialNSpit0 SpecialNSpit1 SpecialAirN SpecialAirNLoop SpecialAirNEnd
SpecialAirNCapture0 SpecialAirNCapture1 EatAir EatFall SpecialAirNDrink0 SpecialAirNDrink1
SpecialAirNSpit0 SpecialAirNSpit1 EatTurnAir SpecialS SpecialAirS SpecialHi1 SpecialHi2
SpecialHi3 SpecialHi4 SpecialAirHi1 SpecialAirHi2 SpecialAirHi3 SpecialAirHi4 SpecialLw1
SpecialLw SpecialLwEnd SpecialAirLwStart SpecialAirLw SpecialAirLwEnd MrSpecialN
MrSpecialAirN LkSpecialNStart LkSpecialNLoop LkSpecialNEnd LkSpecialAirNStart
LkSpecialAirNLoop LkSpecialAirNEnd SsSpecialNStart SsSpecialNHold SsSpecialNCancel
SsSpecialN SsSpecialAirNStart SsSpecialAirN YsSpecialN1 YsSpecialNCapture1_0
YsSpecialNCapture1_1 YsSpecialNCapture2_0 YsSpecialNCapture2_1 YsSpecialAirNCapture2
YsSpecialAirNCapture1_0 YsSpecialAirNCapture1_1 YsSpecialAirN2_0 YsSpecialAirN2_1
FxSpecialNStart FxSpecialNLoop FxSpecialNEnd FxSpecialAirNStart FxSpecialAirNLoop
FxSpecialAirNEnd PkSpecialN PkSpecialAirN LgSpecialN LgSpecialAirN CaSpecialN CaSpecialAirN
NsSpecialNStart NsSpecialNHold0 NsSpecialNHold1 NsSpecialNEnd NsSpecialAirNStart
NsSpecialAirNHold0 NsSpecialAirNHold1 NsSpecialAirNEnd KpSpecialNStart KpSpecialN
KpSpecialNEnd KpSpecialAirNStart KpSpecialAirN KpSpecialAirNEnd PeSpecialLw PeSpecialLwHit
PeSpecialAirLw PeSpecialAirLwHit PpSpecialN PpSpecialAirN DkSpecialNStart DkSpecialNLoop
DkSpecialNCancel DkSpecialN DkSpecialNFull DkSpecialAirNStart DkSpecialAirNLoop
DkSpecialAirNCancel DkSpecialAirN DkSpecialAirNFull ZdSpecialN ZdSpecialAirN
SkSpecialNStart SkSpecialNLoop SkSpecialNCancel SkSpecialNEnd SkSpecialAirNStart
SkSpecialAirNLoop SkSpecialAirNCancel SkSpecialAirNEnd PrSpecialNStartR PrSpecialNStartL
PrSpecialNLoop PrSpecialNFull PrSpecialN1 PrSpecialNTurn PrSpecialNEndR PrSpecialNEndL
PrSpecialAirNStartR PrSpecialAirNStartL PrSpecialAirNLoop PrSpecialAirNFull PrSpecialAirN
PrSpecialN0 PrSpecialAirNEndR0 PrSpecialAirNEndR1 PrSpecialNHit MsSpecialNStart
MsSpecialNLoop MsSpecialNEnd0 MsSpecialNEnd1 MsSpecialAirNStart MsSpecialAirNLoop
MsSpecialAirNEnd0 MsSpecialAirNEnd1 MtSpecialNStart MtSpecialNLoop MtSpecialNLoopFull
MtSpecialNCancel MtSpecialNEnd MtSpecialAirNStart MtSpecialAirNLoop MtSpecialAirNLoopFull
MtSpecialAirNCancel MtSpecialAirNEnd GwSpecialN GwSpecialAirN DrSpecialN DrSpecialAirN
ClSpecialNStart ClSpecialNLoop ClSpecialNEnd ClSpecialAirNStart ClSpecialAirNLoop
ClSpecialAirNEnd FcSpecialNStart FcSpecialNLoop FcSpecialNEnd FcSpecialAirNStart
FcSpecialAirNLoop FcSpecialAirNEnd PcSpecialN PcSpecialAirN GnSpecialN GnSpecialAirN
FeSpecialNStart FeSpecialNLoop FeSpecialNEnd0 FeSpecialNEnd1 FeSpecialAirNStart
FeSpecialAirNLoop FeSpecialAirNEnd0 FeSpecialAirNEnd1 GkSpecialNStart GkSpecialN
GkSpecialNEnd GkSpecialAirNStart GkSpecialAirN GkSpecialAirNEnd
""".split(),
    'Bowser': """
SpecialNStart SpecialN SpecialNEnd SpecialAirNStart SpecialAirN SpecialAirNEnd
SpecialSStart SpecialSHit0_0 SpecialSHit1 SpecialSHit0_1 SpecialSEndF SpecialSEndB
SpecialAirSStart SpecialAirSHit0_0 SpecialAirSHit1 SpecialAirSHit0_1 SpecialAirSEndF
SpecialAirSEndB SpecialHi SpecialAirHi SpecialLw SpecialAirLw SpecialLwLanding
""".split(),
    'Link': """
AttackS42 AppealSR AppealSL SpecialNStart SpecialNLoop SpecialNEnd SpecialAirNStart
SpecialAirNLoop SpecialAirNEnd SpecialS1 SpecialS2 SpecialS1Empty SpecialAirS1 SpecialAirS2
SpecialAirS1Empty SpecialHi SpecialAirHi SpecialLw SpecialAirLw AirCatch AirCatchHit
""".split(),
    'Sheik': """
SpecialNStart SpecialNLoop SpecialNCancel SpecialNEnd SpecialAirNStart SpecialAirNLoop
SpecialAirNCancel SpecialAirNEnd SpecialSStart SpecialS SpecialSEnd SpecialAirSStart
SpecialAirS SpecialAirSEnd SpecialHiStart_0 SpecialHiStart_1 SpecialHi SpecialAirHiStart_0
SpecialAirHiStart_1 SpecialAirHi SpecialLw SpecialLw2 SpecialAirLw SpecialAirLw2
""".split(),
    'Ness': """
AttackS4 AttackHi4 AttackHi4Charge AttackHi4Release AttackLw4 AttackLw4Charge
AttackLw4Release SpecialNStart SpecialNHold SpecialNRelease SpecialNEnd SpecialAirNStart
SpecialAirNHold SpecialAirNRelease SpecialAirNEnd SpecialS SpecialAirS SpecialHiStart
SpecialHiHold SpecialHiEnd SpecialHi SpecialAirHiStart SpecialAirHiHold SpecialAirHiEnd
SpecialAirHi SpecialAirHiRebound SpecialLwStart SpecialLwHold SpecialLwHit SpecialLwEnd
SpecialLwTurn SpecialAirLwStart SpecialAirLwHold SpecialAirLwHit SpecialAirLwEnd
SpecialAirLwTurn
""".split(),
    'Peach': """
Float FloatFallF FloatFallB FloatAttackAirN FloatAttackAirF FloatAttackAirB
FloatAttackAirHi FloatAttackAirLw AttackS4Club AttackS4Pan AttackS4Racket SpecialLw
SpecialAirLw SpecialSStart SpecialSEnd SpecialSJump SpecialAirSStart SpecialAirSEnd_0
SpecialAirSEnd_1 SpecialAirSJump SpecialHiStart SpecialHiEnd SpecialAirHiStart
SpecialAirHiEnd SpecialN SpecialNHit SpecialAirN SpecialAirNHit ItemParasolOpen
ItemParasolFall
""".split(),
    'Popo': """
SpecialN SpecialAirN SpecialS1 SpecialS2 SpecialAirS1 SpecialAirS2 SpecialHiStart_0
SpecialHiThrow_0 SpecialHiThrow2 SpecialHiStart_1 SpecialHiThrow_1 SpecialAirHiStart_0
SpecialAirHiThrow_0 SpecialAirHiThrow2 SpecialAirHiStart_1 SpecialAirHiThrow_1 SpecialLw
SpecialAirLw SpecialS_0 SpecialS_1 SpecialHi_0 SpecialHi_1 SpecialHi_2 SpecialHi_3
SpecialHi_4 SpecialHi_5
""".split(),
    'Pikachu': """
SpecialN SpecialAirN SpecialSStart SpecialSHold SpecialS1 SpecialSEnd SpecialS0
SpecialAirSStart SpecialAirSHold SpecialAirS1 SpecialAirSEnd SpecialAirS0 SpecialHiStart0
SpecialHiStart1 SpecialHiEnd SpecialAirHiStart0 SpecialAirHiStart1 SpecialAirHiEnd
SpecialLwStart SpecialLwLoop0 SpecialLwLoop1 SpecialLwEnd SpecialAirLwStart
SpecialAirLwLoop0 SpecialAirLwLoop1 SpecialAirLwEnd
""".split(),
    'Samus': """
SpecialLw SpecialAirLw SpecialNStart SpecialNHold SpecialNCancel SpecialN SpecialAirNStart
SpecialAirN SpecialS SpecialSSmash SpecialAirS SpecialAirSSmash SpecialHi SpecialAirHi
SpecialLwBomb SpecialAirLwBomb AirCatch AirCatchHit
""".split(),
    'Yoshi': """
GuardOn_0 GuardHold GuardOff GuardDamage GuardOn_1 SpecialN1 SpecialN1_0 SpecialN1_1
SpecialN2_0 SpecialN2_1 SpecialAirN1_0 SpecialAirN1_1 SpecialAirN1_2 SpecialAirN2_0
SpecialAirN2_1 SpecialAirSStart_0 SpecialAirSLoop_0 SpecialAirSLoop_1 SpecialAirSEnd
SpecialAirSStart_1 SpecialAirSLoop_2 SpecialAirSLoop_3 SpecialAirSLanding SpecialHi
SpecialAirHi SpecialLw SpecialLwLanding SpecialAirLw
""".split(),
    'Jigglypuff': """
JumpAerialF1 JumpAerialF2 JumpAerialF3 JumpAerialF4 JumpAerialF5 SpecialNStartR
SpecialNStartL SpecialNLoop SpecialNFull SpecialNRelease SpecialNTurn SpecialNEndR
SpecialNEndL SpecialAirNStartR SpecialAirNStartL SpecialAirNChargeLoop
SpecialAirNChargeFull SpecialAirNChargeRelease SpecialAirNStartTurn SpecialAirNEndR
SpecialAirNEndL SpecialNHit SpecialS SpecialAirS SpecialHiL SpecialAirHiL SpecialHiR
SpecialAirHiR SpecialLwL SpecialAirLwL SpecialLwR SpecialAirLwR
""".split(),
    'Mewtwo': """
SpecialNStart SpecialNLoop SpecialNLoopFull SpecialNCancel SpecialNEnd SpecialAirNStart
SpecialAirNLoop SpecialAirNLoopFull SpecialAirNCancel SpecialAirNEnd SpecialS SpecialAirS
SpecialHiStart SpecialHiLost SpecialHi SpecialAirHiStart SpecialAirHiLost SpecialAirHi
SpecialLw SpecialAirLw
""".split(),
    'Luigi': """
SpecialN SpecialAirN SpecialSStart SpecialSHold SpecialS2 SpecialSEnd SpecialS
SpecialSMisfire SpecialAirSStart SpecialAirSHold SpecialAirS2 SpecialAirSEnd SpecialAirS
SpecialAirSMisfire SpecialHi SpecialAirHi SpecialLw SpecialAirLw
""".split(),
    'Marth': """
SpecialNStart SpecialNLoop SpecialNEnd0 SpecialNEnd1 SpecialAirNStart SpecialAirNLoop
SpecialAirNEnd0 SpecialAirNEnd1 SpecialS1 SpecialS2Hi SpecialS2Lw SpecialS3Hi SpecialS3S
SpecialS3Lw SpecialS4Hi SpecialS4S SpecialS4Lw SpecialAirS1 SpecialAirS2Hi SpecialAirS2Lw
SpecialAirS3Hi SpecialAirS3S SpecialAirS3Lw SpecialAirS4Hi SpecialAirS4S SpecialAirS4Lw
SpecialHi SpecialAirHi SpecialLw SpecialLwHit SpecialAirLw SpecialAirLwHit
""".split(),
    'Zelda': """
SpecialN SpecialAirN SpecialSStart SpecialSLoop SpecialSEnd SpecialAirSStart
SpecialAirSLoop SpecialAirSEnd SpecialHiStart_0 SpecialHiStart_1 SpecialHi
SpecialAirHiStart_0 SpecialAirHiStart_1 SpecialAirHi SpecialLw SpecialLw2 SpecialAirLw
SpecialAirLw2
""".split(),
    'Mr. Game & Watch': """
Attack11 Attack100Start Attack100Loop Attack100End AttackLw3 AttackS4 AttackAirN AttackAirB
AttackAirHi LandingAirN LandingAirB LandingAirHi SpecialN SpecialAirN SpecialS1 SpecialS2
SpecialS3 SpecialS4 SpecialS5 SpecialS6 SpecialS7 SpecialS8 SpecialS9 SpecialAirS1
SpecialAirS2 SpecialAirS3 SpecialAirS4 SpecialAirS5 SpecialAirS6 SpecialAirS7 SpecialAirS8
SpecialAirS9 SpecialHi SpecialAirHi SpecialLw SpecialLwCatch SpecialLwShoot SpecialAirLw
SpecialAirLwCatch SpecialAirLwShoot
""".split(),
    'Master Hand': """
Wait1_0 Wait2_0 Entry Damage Damage2 WaitSweep SweepLoop SweepWait Slap Walk2 WalkLoop
WalkWait WalkShoot Drill RockCrushUp RockCrushWait RockCrushDown PaperCrush Poke1 Poke2
FingerBeamStart FingerBeamLoop FingerBeamEnd FingerGun1 FingerGun2 FingerGun3 BackAirplane1
BackAirplane2 BackAirplane3 BackPunch BackCrush BackDisappear Wait1_1 Grab Cancel
Squeezing0 Squeezing1 Squeeze Throw Slam Fail TagCrush TagApplaud TagRockPaper TagGrab
TagSqueeze TagFail TagCancel Wait1_2 Wait2_1
""".split(),
    'Crazy Hand': """
Wait1_0 Wait2_0 Entry Damage Damage2 WaitSweep SweepLoop SweepWait Slap Walk2 WalkLoop
WalkWait WalkShoot Drill RockCrushUp RockCrushWait RockCrushDown PaperCrush Poke1 Poke2
FingerBeamStart FingerBeamLoop FingerBeamEnd FingerGun1 FingerGun2 FingerGun3 BackAirplane1
BackAirplane2 BackAirplane3 BackPunch BackCrush BackDisappear Wait1_1 Grab Cancel
Squeezing0 Squeezing1 Squeeze Throw Slam Fail TagCrush TagApplaud TagRockPaper TagGrab
TagSqueeze TagFail TagCancel Wait1_2
""".split(),
    'Sandbag': """
WaitReverse
""".split(),
}

SPECIAL_STATES['Dr. Mario'] = SPECIAL_STATES['Mario']
SPECIAL_STATES['Falco'] = SPECIAL_STATES['Fox']
SPECIAL_STATES['Ganondorf'] = SPECIAL_STATES['Captain Falcon']
SPECIAL_STATES['Giga Bowser'] = SPECIAL_STATES['Bowser']
SPECIAL_STATES['Young Link'] = SPECIAL_STATES['Link']
SPECIAL_STATES['Nana'] = SPECIAL_STATES['Popo']
SPECIAL_STATES['Pichu'] = SPECIAL_STATES['Pikachu']
SPECIAL_STATES['Roy'] = SPECIAL_STATES['Marth']


TECH_NAMES = {
    'Passive': 'Tech in place',
    'PassiveStandF': 'Tech roll forward',
    'PassiveStandB': 'Tech roll back',
    'PassiveWall': 'Wall tech',
    'PassiveWallJump': 'Wall tech jump',
    'PassiveCeil': 'Ceiling tech',
}


def fighter_label(port, name):
    """How the whole app names a player's fighter."""
    return f"{name} · P{port + 1}"


def fighter_name(kind, fallback=None):
    try:
        index = int(kind)
    except (TypeError, ValueError):
        return fallback
    return FIGHTER_KINDS[index] if 0 <= index < len(FIGHTER_KINDS) else fallback


def motion_name(value, character=None):
    try:
        action = int(value)
    except (TypeError, ValueError):
        return str(value or '—')
    if 0 <= action < len(COMMON_STATES):
        return COMMON_STATES[action]
    offset = action - len(COMMON_STATES)
    special = SPECIAL_STATES.get(character, ())
    return special[offset] if 0 <= offset < len(special) else f'State {action}'


def state_name(value, character=None):
    """Include the numeric ID in the detailed native/replay inspectors."""
    name = motion_name(value, character)
    if name == f'State {value}' or value is None:
        return name
    try:
        return f'{name} ({int(value)})'
    except (TypeError, ValueError):
        return name


def frame_count(value):
    try:
        count = float(value)
    except (TypeError, ValueError):
        return None
    return round(count, 2) if math.isfinite(count) else None


@dataclass(frozen=True)
class PausedFighter:
    port: int
    character: str
    action: str
    animation_frame: float | None
    hitlag: float | None
    hitstun: float | None
    state_left: int | None = None
    animation_left: int | None = None
    animation_loop: bool = False

    @property
    def motion_timer(self):
        # State is the observed transition, including any freezes or cancels.
        # The animation clock is a fallback, not a promise of actionability.
        if self.state_left:
            return 'State', self.state_left
        if self.animation_left:
            if self.animation_loop:
                return 'Loop', self.animation_left
            if self.action == 'GuardSetOff':
                return 'Shieldstun', self.animation_left
            if self.action.startswith('LandingAir') or self.action == 'LandingFallSpecial':
                return 'Landing lag', self.animation_left
            if self.action == 'KneeBend':
                return 'Jump squat', self.animation_left
            return 'Anim', self.animation_left
        return None


def _remaining(value):
    try:
        ticks = int(value)
    except (TypeError, ValueError, OverflowError):
        return None
    return ticks if ticks > 0 else None


def _same_sample(live, recorded):
    if not recorded:
        return False
    try:
        return (all(str(live[key]) == str(recorded[key]) for key in ('frame', 'port', 'character', 'state'))
                and all(math.isclose(float(live[key]), float(recorded[key]), abs_tol=.001)
                        for key in ('action_frame', 'hitlag', 'x', 'y', 'percent', 'stocks',
                                    'shield', 'facing', 'airborne', 'jumps')
                        if recorded.get(key) not in (None, '')))
    except (KeyError, ValueError, TypeError):
        return False


def paused_fighters(engine):
    """Only show a pair observed together on the actual paused engine frame."""
    if (not engine.get('paused') or not engine.get('presentation_ready') or engine.get('play_on_show')
            or engine.get('seeking') or engine.get('parked') or engine.get('error')):
        return ()
    players = sorted(engine.get('participants', ()), key=lambda player: player['port'])
    frame = engine.get('frame')
    current = {str(row.get('port')): row for row in engine.get('fighters', ())
               if row.get('frame') is not None and str(row['frame']) == str(frame)}
    if len(players) != 2 or any(str(p['port']) not in current for p in players):
        return ()
    # One player's input can change both futures. Only consult replay timing
    # if the entire live pair still follows the tape and matches this frame.
    following = not (engine.get('modified_attempt') or engine.get('recording') or engine.get('replay_muted')
                     or engine.get('opponent') or any(engine.get(key) not in (None, -1)
                     for key in ('takeover', 'edited_port', 'fork_port', 'retained_fork_port')))
    recorded = {str(row.get('port')): row for row in engine.get('source_fighters', ())}
    diverged = (engine.get('fidelity_report') or {}).get('status') == 'diverged'
    matched = following and not diverged and all(
        _same_sample(row, recorded.get(port)) for port, row in current.items()
    )
    output = []
    for player in players:
        port = player['port']
        row = current[str(port)]
        character = fighter_name(row.get('character'), player['character'])
        motion = motion_name(row.get('state'), character)
        state_left = _remaining(row.get('state_left')) if following else None
        if matched and not state_left:
            state_left = _remaining(recorded[str(port)].get('state_left'))
        output.append(PausedFighter(port, character, motion, frame_count(row.get('action_frame')),
                                   frame_count(row.get('hitlag')), frame_count(row.get('hitstun')),
                                   state_left, _remaining(row.get('animation_left')),
                                   str(row.get('animation_loop')) == '1'))
    return tuple(output)
