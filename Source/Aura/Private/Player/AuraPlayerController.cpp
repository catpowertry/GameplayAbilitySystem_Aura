// SixCatCompany.


#include "Player/AuraPlayerController.h"

#include "AbilitySystemBlueprintLibrary.h"
#include "AuraGameplayTag.h"
#include "Aura/Public/Debug/NetDebugMacro.h"
#include "EnhancedInputComponent.h"
#include "Aura/Public/Interaction/EnemyInterface.h"
#include "GameplayTagContainer.h"
#include "EnhancedInputSubsystems.h"
#include "NavigationPath.h"
#include "NavigationSystem.h"
#include "AbilitySystem/AuraAbilitySystemComponent.h"
#include "AbilitySystem/Input/AuraInputComponent.h"
#include "Components/SplineComponent.h"

AAuraPlayerController::AAuraPlayerController()
{
	bReplicates = true;
	Spline = CreateDefaultSubobject<USplineComponent>(TEXT("Spline"));
}

UAuraAbilitySystemComponent* AAuraPlayerController::GetAuraAbilityComponent() 
{
	if (ASC == nullptr)
	{
		ASC = Cast<UAuraAbilitySystemComponent>(UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(GetPawn<APawn>()));
	};
	
	return ASC;
}

void AAuraPlayerController::BeginPlay()
{
	Super::BeginPlay();
	check(AuraMappingContext);
	//获取增强输入本地玩家子系统用于绑定输入映射情景在BeginPlay设置的原因是LocalPlayer还没有准备好无法获取到LocalPlayer
	UEnhancedInputLocalPlayerSubsystem* Subsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(GetLocalPlayer());
	if (Subsystem && AuraMappingContext)
	{
		Subsystem->AddMappingContext(AuraMappingContext, 0);
	}
	//因为是上帝视角所以需要默认显示鼠标并设置鼠标的样式
	bShowMouseCursor = true;
	DefaultMouseCursor = EMouseCursor::Default;
	//设置输入模式
	FInputModeGameAndUI  InputModeData;
	InputModeData.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	InputModeData.SetHideCursorDuringCapture(false);
	SetInputMode(InputModeData);
}

void AAuraPlayerController::PlayerTick(float DeltaTime)
{
	Super::PlayerTick(DeltaTime);
	CursorTrace();
	
	if (bIsAutoRunning == true)
	{
		if (APawn* ControllerPawn = GetPawn())
		{
			if (!Spline) return;
            const FVector Location = Spline->FindLocationClosestToWorldLocation(ControllerPawn->GetActorLocation(),ESplineCoordinateSpace::World);
            const FVector Direction = Spline->FindDirectionClosestToWorldLocation(Location,ESplineCoordinateSpace::World);
            ControllerPawn->AddMovementInput(Direction);
            const float DistanceToLocation = (Location-CachedLocation).Length();
			/*
			 *当角色距离下个位置的距离小于设定的距离时就停止自动行走
			 * 
			 */
            if (DistanceToLocation <= AutoRunAcceptanceRadios)
            {
            	bIsAutoRunning = false;
            }
		}
		
	}
}

void AAuraPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();
	UAuraInputComponent* EnhancedInputComponent = Cast<UAuraInputComponent>(InputComponent);
	
	/*
	 *一个IA有三种状态按下，持续，松开分别触发
	 * 从InputActionConfig中拉出资产实现按键绑定
	 * 可使用而不是一直使用，类似Move 这种要一直使用的就需要专门绑定，而像技能释放这种释放次数不多所以就需要用这种资产方式绑定
	 */
	EnhancedInputComponent->BindAbilityActions(InputConfig , this ,&AAuraPlayerController::AbilityInputPressed,&ThisClass::AbilityInputReleased,&ThisClass::AbilityInputHeld);
	
	EnhancedInputComponent->BindAction(MoveAction,ETriggerEvent::Triggered,this,&AAuraPlayerController::Move);
}

void AAuraPlayerController::Move(const FInputActionValue& InputActionValue)
{
	const FVector2D InputAxisVector=InputActionValue.Get<FVector2D>();
	const FRotator Rotation=GetControlRotation();
	const FRotator YawRotation(Rotation.Pitch,Rotation.Yaw,Rotation.Roll);
	
	const FVector ForwardDirection=FRotationMatrix(YawRotation).GetUnitAxis(EAxis::X);
	const FVector RightDirection=FRotationMatrix(YawRotation).GetUnitAxis(EAxis::Y);
	if (APawn* ControllerPawn=GetPawn<APawn>())
	{
		ControllerPawn->AddMovementInput(ForwardDirection,InputAxisVector.Y);
		ControllerPawn->AddMovementInput(RightDirection,InputAxisVector.X);
	}
	
}

/*
 *
 * 光标指向角色的光标指示修改
 * 高亮光改变
 */
void AAuraPlayerController::CursorTrace()
{
	GetHitResultUnderCursor(ECC_Visibility,false ,CursorHit);
	if (!CursorHit.bBlockingHit)return;
	
	LastActor=CurrentActor;
	CurrentActor=Cast<IEnemyInterface>(CursorHit.GetActor());
	
	if (CurrentActor == LastActor)
	{
		return;
	}
	if (CurrentActor != LastActor)
	{
		if (CurrentActor) CurrentActor->HighLightActor();
		if (LastActor) LastActor->UnhighLightActor();
	}
}

void AAuraPlayerController::AbilityInputPressed(
FGameplayTag Tag)
{
	if (Tag != FAuraGameplayTags::Get().InputTag_LMB)
	{
		if (GetAuraAbilityComponent())
		{ 
			ASC->AbilityInputTagPressed(Tag);
		}
		return;
	}
	if (CurrentActor)
	{
		if (GetAuraAbilityComponent())
		{ 
			ASC->AbilityInputTagPressed(Tag);
		}
	}
	else
	{
		/*
		 *
		 * 从左键开始按下之后就开始执行，一直执行到松开按键，第一次开始获取到的为0
		 */
		FollowTime  += GetWorld()->GetDeltaSeconds();
		GetHitResultUnderCursor(ECC_Visibility,false,CursorHit);
		CachedLocation = CursorHit.ImpactPoint;
	}
}

void AAuraPlayerController::AbilityInputReleased(
FGameplayTag Tag)
{
	if (Tag != FAuraGameplayTags::Get().InputTag_LMB)
	{
		if (GetAuraAbilityComponent())
		{
        ASC->AbilityInputTagReleased(Tag);
        }
	}
	if (CurrentActor)
	{
		if (GetAuraAbilityComponent())
		{
			ASC->AbilityInputTagReleased(Tag);
		}
	}
	else
	{
		APawn* ControllerPawn = GetPawn();
		if (FollowTime <= ShortPressedTime && ControllerPawn)
		{
			
			//获取导航系统，从而可以通过系统来获取正确的路径点，导航系统会根据地形和障碍物来计算路径
			/*
			 *智能化获取行走路径，
			 * 获取导航系统，使用FindPathToLocationSynchronously函数以鼠标获取的目标点为参数获取正确的坐标，将坐标储存在NavPath中，NavPath中储存了所有的路径点
			 * 添加Spline坐标：随后使用遍历将所有的坐标点都添加进Spline中，作为角色行走的路径点
			 * 角色通过Spline行走：在PlayerTick中获取角色的路径点的最近位置，让角色移动到这个最近位置就可以了，在到达最终路径点后将自动行走设置为false
			 */
			UNavigationSystemV1* NavSV1 = UNavigationSystemV1::GetNavigationSystem(this);
			NET_DETAILMESSAGELOG(TEXT("NavigationSystemIs(%s)"),NavSV1 ? TEXT("true") : TEXT("false"));
			if (UNavigationPath* NavPath = UNavigationSystemV1::FindPathToLocationSynchronously(this,ControllerPawn->GetActorLocation(),CachedLocation))
			{
				Spline->ClearSplinePoints();
				for (const FVector& PathPoint : NavPath->PathPoints)
				{
					Spline->AddSplinePoint(PathPoint,ESplineCoordinateSpace::World);
					DrawDebugSphere(GetWorld(),PathPoint,20.f,12,FColor::Red,true,5.f);
				}
				CachedLocation = NavPath->PathPoints[NavPath->PathPoints.Num()-1];
				bIsAutoRunning = true;
				NET_DETAILMESSAGELOG(TEXT("NavTest:PathNavIsValid(%s)"),NavPath ? TEXT("true") : TEXT("false"));
				/*
				 *
				 * 联机测试宏
				 */
				NET_DETAILMESSAGELOG(TEXT("Nav:PathPoint:%s"),*CachedLocation.ToString());
			}
			FollowTime = 0.f;
		}
		
	}
	
	
}

void AAuraPlayerController::AbilityInputHeld(
FGameplayTag Tag)
{
	if (Tag != FAuraGameplayTags::Get().InputTag_LMB)							
	{
		if (GetAuraAbilityComponent())
		{ 
			ASC->AbilityInputTagHeld(Tag);
		}
		return;
	}
	if (CurrentActor)
	{
		if (GetAuraAbilityComponent())
        { 
        	ASC->AbilityInputTagHeld(Tag);
        }
	}
	else
	{
        GetHitResultUnderCursor(ECC_Visibility,false,CursorHit);
        CachedLocation = CursorHit.ImpactPoint;
        if (APawn* SelfPawn = GetPawn())
        {
        	const FVector WorldVector = (CachedLocation - SelfPawn->GetActorLocation()).GetSafeNormal();
	        SelfPawn->AddMovementInput(WorldVector);
        }
	}
}
