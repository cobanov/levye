//========= Copyright Valve Corporation, All rights reserved. ============//
//
// Purpose: Crowbar. Levye mod: right click throws it, it sticks where it
//          lands, right click (or reload) pulls it back to the hand.
//
//=============================================================================//

#ifndef HL2MP_WEAPON_CROWBAR_H
#define HL2MP_WEAPON_CROWBAR_H
#pragma once


#include "weapon_hl2mpbasehlmpcombatweapon.h"
#include "weapon_hl2mpbasebasebludgeon.h"


#ifdef CLIENT_DLL
#define CWeaponCrowbar C_WeaponCrowbar
#endif

//-----------------------------------------------------------------------------
// CWeaponCrowbar
//-----------------------------------------------------------------------------

class CWeaponCrowbar : public CBaseHL2MPBludgeonWeapon
{
public:
	DECLARE_CLASS( CWeaponCrowbar, CBaseHL2MPBludgeonWeapon );

	DECLARE_NETWORKCLASS();
	DECLARE_PREDICTABLE();

#ifndef CLIENT_DLL
	DECLARE_ACTTABLE();
#endif

	CWeaponCrowbar();

	virtual void	Precache( void );

	float		GetRange( void );
	float		GetFireRate( void );

	void		AddViewKick( void );
	float		GetDamageForActivity( Activity hitActivity );
	void		SecondaryAttack( void )	{	return;	}

	virtual void	ItemPostFrame( void );
	virtual bool	Deploy( void );
	virtual bool	Holster( CBaseCombatWeapon *pSwitchingTo = NULL );

	void		Drop( const Vector &vecVelocity );

	// Levye: true from the start of the throw until the crowbar is back in the hand.
	bool		IsThrown( void ) const { return m_bThrown; }

	// Animation event
#ifndef CLIENT_DLL
	virtual void Operator_HandleAnimEvent( animevent_t *pEvent, CBaseCombatCharacter *pOperator );
	void HandleAnimEventMeleeHit( animevent_t *pEvent, CBaseCombatCharacter *pOperator );
	int WeaponMeleeAttack1Condition( float flDot, float flDist );

	virtual void	UpdateOnRemove( void );

	// Called by the flying crowbar when it reaches the hand again.
	void		OnLevyeCaught( void );
#endif

	CWeaponCrowbar( const CWeaponCrowbar & );

	// Public so the levye_test console command can drive them without input.
	void		StartThrow( void );
	void		StartRecall( void );

private:
	void		ReleaseThrow( void );

	CNetworkVar( bool,	m_bThrown );
	CNetworkVar( float,	m_flReleaseTime );	// > 0 while the throw swing is winding up

#ifndef CLIENT_DLL
	EHANDLE		m_hProjectile;
#endif
};


#endif // HL2MP_WEAPON_CROWBAR_H
