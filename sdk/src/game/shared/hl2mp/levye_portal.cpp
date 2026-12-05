//========= Levye mod ===========================================================//
//
// Purpose: Portals opened where the thrown crowbar sticks. See levye_portal.h.
//
//=============================================================================//

#include "cbase.h"
#include "hl2mp/levye_portal.h"
#include "in_buttons.h"

#ifdef CLIENT_DLL
	#include "model_types.h"
	#include "view_shared.h"
	#include "viewrender.h"
	#include "baseclientrendertargets.h"
	#include "materialsystem/imaterialsystem.h"
	#include "materialsystem/imaterialsystemhardwareconfig.h"
	#include "materialsystem/imesh.h"
	#include "materialsystem/imaterial.h"
	#include "materialsystem/itexture.h"
	#include "materialsystem/MaterialSystemUtil.h"
	#include "KeyValues.h"
	#include "iefx.h"
	#include "dlight.h"
	#include "view.h"
#else
	#include "IEffects.h"
	#include "itempents.h"
	#include "ipredictionsystem.h"
	#include "shake.h"
#endif

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

#define LEVYE_PORTAL_OPEN_TIME	0.25f	// seconds to grow from a point to full size

// Blue and orange, like the crowbar's return and throw trails.
static const color32 s_LevyePortalColors[LEVYE_PORTAL_COLORS] =
{
	{ 70, 170, 255, 255 },
	{ 255, 130, 30, 255 },
};

static CUtlVector<CLevyePortal *> s_LevyePortals;


//-----------------------------------------------------------------------------
// Networking
//-----------------------------------------------------------------------------
IMPLEMENT_NETWORKCLASS_ALIASED( LevyePortal, DT_LevyePortal )

BEGIN_NETWORK_TABLE( CLevyePortal, DT_LevyePortal )
#ifdef CLIENT_DLL
	RecvPropEHandle( RECVINFO( m_hLinked ) ),
	RecvPropInt( RECVINFO( m_nColorIndex ) ),
	RecvPropTime( RECVINFO( m_flOpenTime ) ),
#else
	SendPropEHandle( SENDINFO( m_hLinked ) ),
	SendPropInt( SENDINFO( m_nColorIndex ), 1, SPROP_UNSIGNED ),
	SendPropTime( SENDINFO( m_flOpenTime ) ),
#endif
END_NETWORK_TABLE()

LINK_ENTITY_TO_CLASS( levye_portal, CLevyePortal );


//-----------------------------------------------------------------------------
// Shared
//-----------------------------------------------------------------------------
CLevyePortal::CLevyePortal()
{
	m_nColorIndex = LEVYE_PORTAL_BLUE;
	m_flOpenTime = 0.0f;
#ifdef CLIENT_DLL
	m_iViewSlot = -1;
#endif
	s_LevyePortals.AddToTail( this );
}

CLevyePortal::~CLevyePortal()
{
	s_LevyePortals.FindAndRemove( this );
}

int CLevyePortal::GetPortalCount( void )
{
	return s_LevyePortals.Count();
}

CLevyePortal *CLevyePortal::GetPortal( int i )
{
	return s_LevyePortals[i];
}

void CLevyePortal::GetBasis( Vector *pForward, Vector *pRight, Vector *pUp ) const
{
	AngleVectors( GetAbsAngles(), pForward, pRight, pUp );
}

// In through this one, out of the linked one: forward flips (in becomes out),
// right flips with it so the picture is not mirrored, up stays up.
Vector CLevyePortal::TransformDir( const Vector &vecDir ) const
{
	CLevyePortal *pOut = GetLinked();
	if ( !pOut )
		return vecDir;

	Vector f, r, u, f2, r2, u2;
	GetBasis( &f, &r, &u );
	pOut->GetBasis( &f2, &r2, &u2 );

	return f2 * -DotProduct( vecDir, f ) + r2 * -DotProduct( vecDir, r ) + u2 * DotProduct( vecDir, u );
}

Vector CLevyePortal::TransformPoint( const Vector &vecPoint ) const
{
	CLevyePortal *pOut = GetLinked();
	if ( !pOut )
		return vecPoint;

	return pOut->GetAbsOrigin() + TransformDir( vecPoint - GetAbsOrigin() );
}

bool CLevyePortal::IsInsideOval( const Vector &vecPoint, float flScale ) const
{
	Vector r, u;
	GetBasis( NULL, &r, &u );

	Vector vecDelta = vecPoint - GetAbsOrigin();
	float x = DotProduct( vecDelta, r ) / ( LEVYE_PORTAL_HALF_WIDTH * flScale );
	float y = DotProduct( vecDelta, u ) / ( LEVYE_PORTAL_HALF_HEIGHT * flScale );
	return x * x + y * y <= 1.0f;
}


#ifndef CLIENT_DLL

//-----------------------------------------------------------------------------
// Server: opening, closing and walking through
//-----------------------------------------------------------------------------
#define LEVYE_PORTAL_SOUND_OPEN		"Weapon_PhysCannon.Launch"
#define LEVYE_PORTAL_SOUND_CLOSE	"Weapon_PhysCannon.Drop"
#define LEVYE_PORTAL_SOUND_ENTER	"Weapon_PhysCannon.Pickup"

#define LEVYE_PORTAL_EXIT_SPEED		150.0f	// come out at least this fast, so a standing jump-in does not fall straight back
#define LEVYE_PORTAL_FLOOR_POP_SPEED	260.0f	// out of a floor: up at least this fast...
#define LEVYE_PORTAL_FLOOR_STEP_SPEED	120.0f	// ...and this fast to the side, to land beside the portal

static void LevyePortalFlash( const Vector &vecPos, const color32 &color, float flRadius, float flTime )
{
	CDisablePredictionFiltering disabler;
	CPVSFilter filter( vecPos );
	te->DynamicLight( filter, 0.0f, &vecPos, color.r, color.g, color.b, 2, flRadius, flTime, flRadius / flTime );
}

CLevyePortal *CLevyePortal::Create( CBaseEntity *pOwner, int nColor, const Vector &vecCenter, const QAngle &angles )
{
	CLevyePortal *pPortal = static_cast<CLevyePortal *>( CreateEntityByName( "levye_portal" ) );
	if ( !pPortal )
		return NULL;

	pPortal->m_nColorIndex = clamp( nColor, 0, LEVYE_PORTAL_COLORS - 1 );
	pPortal->SetOwnerEntity( pOwner );
	UTIL_SetOrigin( pPortal, vecCenter );
	pPortal->SetAbsAngles( angles );
	DispatchSpawn( pPortal );
	return pPortal;
}

void CLevyePortal::Precache( void )
{
	PrecacheScriptSound( LEVYE_PORTAL_SOUND_OPEN );
	PrecacheScriptSound( LEVYE_PORTAL_SOUND_CLOSE );
	PrecacheScriptSound( LEVYE_PORTAL_SOUND_ENTER );
}

void CLevyePortal::Spawn( void )
{
	Precache();

	SetSolid( SOLID_NONE );
	SetMoveType( MOVETYPE_NONE );
	AddEffects( EF_NOSHADOW );

	m_flOpenTime = gpGlobals->curtime;

	Vector f;
	GetBasis( &f, NULL, NULL );
	LevyePortalFlash( GetAbsOrigin() + f * 16.0f, s_LevyePortalColors[m_nColorIndex], 220.0f, 0.4f );
	EmitSound( LEVYE_PORTAL_SOUND_OPEN );
}

int CLevyePortal::UpdateTransmitState( void )
{
	// Players must know both ends, wherever they stand, to see through them.
	return SetTransmitState( FL_EDICT_ALWAYS );
}

void CLevyePortal::Fizzle( void )
{
	Vector f;
	GetBasis( &f, NULL, NULL );
	LevyePortalFlash( GetAbsOrigin() + f * 16.0f, s_LevyePortalColors[m_nColorIndex], 160.0f, 0.3f );

	CPASAttenuationFilter filter( GetAbsOrigin(), LEVYE_PORTAL_SOUND_CLOSE );
	EmitSound( filter, 0, LEVYE_PORTAL_SOUND_CLOSE, &GetAbsOrigin() );

	UTIL_Remove( this );
}

ConVar levye_portal_debug( "levye_portal_debug", "0", FCVAR_GAMEDLL, "1: print why a portal cannot open. 2: also print the enter decision every tick" );

enum LevyeFit_t
{
	LEVYE_FIT_OK,
	LEVYE_FIT_EDGE,		// hangs over an edge, or a wall is in the way in front
	LEVYE_FIT_BLOCKED,	// the sample starts inside something
	LEVYE_FIT_NOT_FLAT,
	LEVYE_FIT_STEP,		// a step in the surface
	LEVYE_FIT_SKY,
	LEVYE_FIT_GLASS,
	LEVYE_FIT_NOT_WORLD,	// doors and other brushes move or break
	LEVYE_FIT_COVERED,	// a ceiling, beam or prop in front of the face
	LEVYE_FIT_OVERLAP,	// on top of the other portal
	LEVYE_FIT_COUNT
};

static const char *s_LevyeFitNames[LEVYE_FIT_COUNT] =
{
	"ok", "edge", "inside", "not flat", "step", "sky/nodraw", "glass/grate", "not world", "covered", "overlaps other"
};

static void LevyeFitReport( const char *pszWhat, const Vector &vecStart, const trace_t &tr )
{
	Msg( "  %s from (%.0f %.0f %.0f): startsolid %d frac %.2f surface %s\n", pszWhat,
		vecStart.x, vecStart.y, vecStart.z, tr.startsolid, tr.fraction, tr.surface.name ? tr.surface.name : "-" );
}

// The samples can miss a thin ceiling or beam that meets the wall between them, and
// they only look 8 units out. Lines across the face just in front of it, and short
// rays out from the rim, catch what would cut the portal or wall in its exit.
static bool LevyePortalFaceIsOpen( const Vector &vecCenter, const Vector &f, const Vector &r, const Vector &u, bool bVerbose )
{
	static const float s_Chords[] = { 0.0f, 0.5f, -0.5f, 0.85f, -0.85f };
	const Vector vecFace = vecCenter + f * 2.0f;
	trace_t tr;

	for ( int i = 0; i < ARRAYSIZE( s_Chords ); i++ )
	{
		float c = s_Chords[i];
		float flSpan = sqrtf( 1.0f - c * c ) * 0.95f;

		Vector vecUp = u * ( LEVYE_PORTAL_HALF_HEIGHT * flSpan );
		Vector vecStart = vecFace + r * ( c * LEVYE_PORTAL_HALF_WIDTH ) + vecUp;
		UTIL_TraceLine( vecStart, vecStart - vecUp * 2.0f, MASK_SOLID_BRUSHONLY, NULL, COLLISION_GROUP_NONE, &tr );
		if ( tr.startsolid || tr.fraction < 1.0f )
		{
			if ( bVerbose )
				LevyeFitReport( "vertical chord", vecStart, tr );
			return false;
		}

		Vector vecSide = r * ( LEVYE_PORTAL_HALF_WIDTH * flSpan );
		vecStart = vecFace + u * ( c * LEVYE_PORTAL_HALF_HEIGHT ) + vecSide;
		UTIL_TraceLine( vecStart, vecStart - vecSide * 2.0f, MASK_SOLID_BRUSHONLY, NULL, COLLISION_GROUP_NONE, &tr );
		if ( tr.startsolid || tr.fraction < 1.0f )
		{
			if ( bVerbose )
				LevyeFitReport( "horizontal chord", vecStart, tr );
			return false;
		}
	}

	for ( int i = 0; i <= 16; i++ )
	{
		Vector vecStart = vecFace;
		if ( i < 16 )
		{
			float flAngle = i * ( 2.0f * M_PI_F / 16 );
			vecStart += r * ( cosf( flAngle ) * LEVYE_PORTAL_HALF_WIDTH * 0.95f )
				+ u * ( sinf( flAngle ) * LEVYE_PORTAL_HALF_HEIGHT * 0.95f );
		}
		UTIL_TraceLine( vecStart, vecStart + f * 16.0f, MASK_SOLID_BRUSHONLY, NULL, COLLISION_GROUP_NONE, &tr );
		if ( tr.startsolid || tr.fraction < 1.0f )
		{
			if ( bVerbose )
				LevyeFitReport( "outward ray", vecStart, tr );
			return false;
		}
	}

	return true;
}

// The oval's edge, a ring halfway in and its centre must all lie on one flat
// piece of world, with open space in front of it.
static LevyeFit_t LevyePortalFits( const Vector &vecCenter, const Vector &f, const Vector &r, const Vector &u, CLevyePortal *pAvoid, bool bVerbose = false )
{
	static const struct { float flScale; int nCount; } s_Rings[] = { { 1.0f, 16 }, { 0.5f, 8 }, { 0.0f, 1 } };

	for ( int iRing = 0; iRing < ARRAYSIZE( s_Rings ); iRing++ )
	{
		for ( int i = 0; i < s_Rings[iRing].nCount; i++ )
		{
			float flAngle = i * ( 2.0f * M_PI_F / s_Rings[iRing].nCount );
			Vector vecPoint = vecCenter
				+ r * ( cosf( flAngle ) * LEVYE_PORTAL_HALF_WIDTH * s_Rings[iRing].flScale )
				+ u * ( sinf( flAngle ) * LEVYE_PORTAL_HALF_HEIGHT * s_Rings[iRing].flScale );

			trace_t tr;
			UTIL_TraceLine( vecPoint + f * 8.0f, vecPoint - f * 8.0f, MASK_SOLID_BRUSHONLY, NULL, COLLISION_GROUP_NONE, &tr );

			LevyeFit_t eFit = LEVYE_FIT_OK;
			if ( tr.startsolid )
				eFit = LEVYE_FIT_BLOCKED;
			else if ( tr.fraction >= 1.0f )
				eFit = LEVYE_FIT_EDGE;
			else if ( DotProduct( tr.plane.normal, f ) < 0.99f )
				eFit = LEVYE_FIT_NOT_FLAT;
			else if ( fabsf( DotProduct( tr.endpos - vecCenter, f ) ) > 1.0f )
				eFit = LEVYE_FIT_STEP;
			else if ( tr.surface.flags & ( SURF_SKY | SURF_NODRAW ) )
				eFit = LEVYE_FIT_SKY;
			else if ( tr.contents & ( CONTENTS_WINDOW | CONTENTS_GRATE ) )
				eFit = LEVYE_FIT_GLASS;
			else if ( !tr.m_pEnt || !tr.m_pEnt->IsWorld() )
				eFit = LEVYE_FIT_NOT_WORLD;

			if ( eFit != LEVYE_FIT_OK )
			{
				if ( bVerbose )
				{
					Msg( "  ring %.1f sample %d at (%.0f %.0f %.0f): %s, frac %.2f normal (%.2f %.2f %.2f) depth %.1f surface %s ent %s\n",
						s_Rings[iRing].flScale, i, vecPoint.x, vecPoint.y, vecPoint.z, s_LevyeFitNames[eFit],
						tr.fraction, tr.plane.normal.x, tr.plane.normal.y, tr.plane.normal.z,
						DotProduct( tr.endpos - vecCenter, f ), tr.surface.name ? tr.surface.name : "-",
						tr.m_pEnt ? tr.m_pEnt->GetClassname() : "-" );
				}
				return eFit;
			}
		}
	}

	if ( !LevyePortalFaceIsOpen( vecCenter, f, r, u, bVerbose ) )
		return LEVYE_FIT_COVERED;

	if ( pAvoid )
	{
		Vector f2;
		pAvoid->GetBasis( &f2, NULL, NULL );
		Vector vecDelta = vecCenter - pAvoid->GetAbsOrigin();
		if ( DotProduct( f2, f ) > 0.99f && fabsf( DotProduct( vecDelta, f ) ) < 2.0f )
		{
			float x = DotProduct( vecDelta, r ) / ( 2.0f * LEVYE_PORTAL_HALF_WIDTH );
			float y = DotProduct( vecDelta, u ) / ( 2.0f * LEVYE_PORTAL_HALF_HEIGHT );
			if ( x * x + y * y < 1.0f )
				return LEVYE_FIT_OVERLAP;
		}
	}

	return LEVYE_FIT_OK;
}

struct LevyeOffset_t
{
	float x, y;
};

static int LevyeOffsetCompare( const LevyeOffset_t *a, const LevyeOffset_t *b )
{
	float da = a->x * a->x + a->y * a->y;
	float db = b->x * b->x + b->y * b->y;
	return ( da < db ) ? -1 : ( da > db ) ? 1 : 0;
}

bool LevyePortal_FindPlacement( const Vector &vecHit, const Vector &vecNormal, const Vector &vecUpHint,
	CLevyePortal *pAvoid, Vector &vecCenter, QAngle &angles )
{
	Vector f = vecNormal;
	if ( VectorNormalize( f ) < 0.5f )
		return false;

	// Walls stand upright; floors and ceilings point the way the player threw.
	Vector u = ( fabsf( f.z ) < 0.7f ) ? Vector( 0, 0, 1 ) : vecUpHint;
	u -= f * DotProduct( u, f );
	if ( VectorNormalize( u ) < 0.01f )
	{
		u = Vector( 1, 0, 0 ) - f * f.x;
		VectorNormalize( u );
	}

	// Both sides build the basis from the angles, so take it back from them too.
	VectorAngles( f, u, angles );
	Vector r;
	AngleVectors( angles, &f, &r, &u );

	// The hit point first, then nudges along the surface, nearest first. Up and
	// down reach farther: a crowbar stuck near the floor still gets a portal
	// standing on it (half the portal's height and then some).
	static CUtlVector<LevyeOffset_t> s_Offsets;
	if ( s_Offsets.Count() == 0 )
	{
		const int nRangeX = 6;
		const int nRangeY = 10;
		const float flStep = 8.0f;
		for ( int y = -nRangeY; y <= nRangeY; y++ )
		{
			for ( int x = -nRangeX; x <= nRangeX; x++ )
			{
				LevyeOffset_t offset = { x * flStep, y * flStep };
				s_Offsets.AddToTail( offset );
			}
		}
		s_Offsets.Sort( LevyeOffsetCompare );
	}

	bool bDebug = levye_portal_debug.GetBool();
	int nFails[LEVYE_FIT_COUNT] = {};
	for ( int i = 0; i < s_Offsets.Count(); i++ )
	{
		Vector vecTry = vecHit + r * s_Offsets[i].x + u * s_Offsets[i].y;
		LevyeFit_t eFit = LevyePortalFits( vecTry, f, r, u, pAvoid, bDebug && i == 0 );
		if ( eFit == LEVYE_FIT_OK )
		{
			vecCenter = vecTry;
			return true;
		}
		nFails[eFit]++;
	}

	if ( bDebug )
	{
		Msg( "levye_portal: no fit at (%.0f %.0f %.0f) normal (%.2f %.2f %.2f), %d tries:",
			vecHit.x, vecHit.y, vecHit.z, f.x, f.y, f.z, s_Offsets.Count() );
		for ( int i = 1; i < LEVYE_FIT_COUNT; i++ )
		{
			if ( nFails[i] )
				Msg( " %s %d", s_LevyeFitNames[i], nFails[i] );
		}
		Msg( "\n" );
	}
	return false;
}

// Moves vecOrigin a little out or along the exit until the player's box is free.
static bool LevyeFindFreeSpot( CBasePlayer *pPlayer, Vector &vecOrigin, const Vector &f, const Vector &u )
{
	static const float s_Out[] = { 0.0f, 8.0f, 16.0f, 32.0f, 48.0f };
	static const float s_Up[] = { 0.0f, 4.0f, -4.0f, 8.0f, -8.0f, 12.0f, 16.0f, -16.0f, 24.0f, -24.0f, 32.0f, -32.0f, 40.0f, -40.0f };

	Vector vecMins = pPlayer->GetPlayerMins();
	Vector vecMaxs = pPlayer->GetPlayerMaxs();

	for ( int i = 0; i < ARRAYSIZE( s_Out ); i++ )
	{
		for ( int j = 0; j < ARRAYSIZE( s_Up ); j++ )
		{
			Vector vecTry = vecOrigin + f * s_Out[i] + u * s_Up[j];
			trace_t tr;
			UTIL_TraceHull( vecTry, vecTry, vecMins, vecMaxs, MASK_PLAYERSOLID, pPlayer, COLLISION_GROUP_PLAYER_MOVEMENT, &tr );
			if ( !tr.startsolid && !tr.allsolid )
			{
				vecOrigin = vecTry;
				return true;
			}
		}
	}

	return false;
}

bool CLevyePortal::TryTeleportPlayer( CBasePlayer *pPlayer )
{
	CLevyePortal *pOut = GetLinked();
	if ( !pOut )
		return false;

	Vector f, r, u;
	GetBasis( &f, &r, &u );

	Vector vecMins = pPlayer->GetPlayerMins();
	Vector vecMaxs = pPlayer->GetPlayerMaxs();
	Vector vecHalf = ( vecMaxs - vecMins ) * 0.5f;
	Vector vecCenter = pPlayer->GetAbsOrigin() + ( vecMins + vecMaxs ) * 0.5f;

	// How far the box reaches toward the surface from its centre, and the gap left.
	float flExtent = fabsf( f.x ) * vecHalf.x + fabsf( f.y ) * vecHalf.y + fabsf( f.z ) * vecHalf.z;
	float flDist = DotProduct( vecCenter - GetAbsOrigin(), f );
	if ( flDist < -flExtent || flDist > flExtent + 64.0f )
		return false;
	if ( !IsInsideOval( vecCenter ) )
		return false;

	float flGap = flDist - flExtent;
	Vector vecVel = pPlayer->GetAbsVelocity();
	float flInto = -DotProduct( vecVel, f );

	bool bEnter = false;
	if ( flInto > 1.0f && flGap < 2.0f + flInto * gpGlobals->interval_per_tick * 1.5f )
	{
		// Moving in and would touch it before the next command: go through before
		// the wall stops the box (and before a hard landing hurts).
		bEnter = true;
	}
	else if ( flGap < 2.0f )
	{
		if ( f.z > 0.7f )
		{
			// Standing on a floor portal: drop in.
			bEnter = true;
		}
		else
		{
			// Pressed against it: the wall stops the box, so go by the keys held.
			Vector vecFwd, vecRight;
			AngleVectors( QAngle( 0.0f, pPlayer->EyeAngles().y, 0.0f ), &vecFwd, &vecRight, NULL );

			Vector vecWish( 0.0f, 0.0f, 0.0f );
			int nButtons = pPlayer->m_nButtons;
			if ( nButtons & IN_FORWARD )	vecWish += vecFwd;
			if ( nButtons & IN_BACK )		vecWish -= vecFwd;
			if ( nButtons & IN_MOVERIGHT )	vecWish += vecRight;
			if ( nButtons & IN_MOVELEFT )	vecWish -= vecRight;
			if ( nButtons & IN_JUMP )		vecWish.z += 1.0f;

			bEnter = DotProduct( vecWish, f ) < -0.3f;
		}
	}

	if ( levye_portal_debug.GetInt() >= 2 )
	{
		Msg( "levye_portal #%d: dist %.1f gap %.1f into %.0f enter %d\n", entindex(), flDist, flGap, flInto, bEnter );
	}

	if ( !bEnter )
		return false;

	Vector f2, r2, u2;
	pOut->GetBasis( &f2, &r2, &u2 );

	// The same spot relative to the exit, then just clear of its surface.
	Vector vecOutCenter = TransformPoint( vecCenter );
	float flOutExtent = fabsf( f2.x ) * vecHalf.x + fabsf( f2.y ) * vecHalf.y + fabsf( f2.z ) * vecHalf.z;
	vecOutCenter += f2 * ( flOutExtent + 1.0f - DotProduct( vecOutCenter - pOut->GetAbsOrigin(), f2 ) );

	Vector vecOrigin = vecOutCenter - ( vecMins + vecMaxs ) * 0.5f;
	if ( !LevyeFindFreeSpot( pPlayer, vecOrigin, f2, u2 ) )
	{
		if ( levye_portal_debug.GetBool() )
		{
			Msg( "levye_portal #%d: no room for the player at the exit (%.0f %.0f %.0f)\n",
				entindex(), vecOrigin.x, vecOrigin.y, vecOrigin.z );
		}
		return false;
	}

	// Speed turns with the portal; never come out heading back in.
	Vector vecOutVel = TransformDir( vecVel );
	float flOut = DotProduct( vecOutVel, f2 );
	if ( flOut < LEVYE_PORTAL_EXIT_SPEED )
	{
		vecOutVel += f2 * ( LEVYE_PORTAL_EXIT_SPEED - flOut );
	}

	// So does the view. Players cannot roll, so drop it.
	Vector vecEyeFwd, vecEyeUp;
	AngleVectors( pPlayer->EyeAngles(), &vecEyeFwd, NULL, &vecEyeUp );
	QAngle angOut;
	VectorAngles( TransformDir( vecEyeFwd ), TransformDir( vecEyeUp ), angOut );
	angOut.x = clamp( AngleNormalize( angOut.x ), -89.0f, 89.0f );
	angOut.y = AngleNormalize( angOut.y );
	angOut.z = 0.0f;

	// Coming up out of a floor slowly (walked into a wall, out of the floor) would
	// only lift the player a few inches and drop them straight back in: pop up
	// higher and step off toward where they face.
	if ( f2.z > 0.7f && DotProduct( vecOutVel, f2 ) < LEVYE_PORTAL_FLOOR_POP_SPEED )
	{
		vecOutVel += f2 * ( LEVYE_PORTAL_FLOOR_POP_SPEED - DotProduct( vecOutVel, f2 ) );

		float flYaw = DEG2RAD( angOut.y );
		Vector vecSide( cosf( flYaw ), sinf( flYaw ), 0.0f );
		float flSide = DotProduct( vecOutVel, vecSide );
		if ( flSide < LEVYE_PORTAL_FLOOR_STEP_SPEED )
		{
			vecOutVel += vecSide * ( LEVYE_PORTAL_FLOOR_STEP_SPEED - flSide );
		}
	}

	pPlayer->SetGroundEntity( NULL );
	pPlayer->Teleport( &vecOrigin, NULL, &vecOutVel );
	pPlayer->SnapEyeAngles( angOut );
	pPlayer->m_Local.m_flFallVelocity = 0.0f;

	const color32 &colorOut = s_LevyePortalColors[ pOut->m_nColorIndex ];
	LevyePortalFlash( GetAbsOrigin() + f * 24.0f, s_LevyePortalColors[m_nColorIndex], 160.0f, 0.2f );
	LevyePortalFlash( pOut->GetAbsOrigin() + f2 * 24.0f, colorOut, 200.0f, 0.3f );
	pOut->EmitSound( LEVYE_PORTAL_SOUND_ENTER );

	color32 tint = colorOut;
	tint.a = 40;
	UTIL_ScreenFade( pPlayer, tint, 0.2f, 0.0f, FFADE_IN );

	return true;
}

static float s_flLevyeNextPortalTime[ MAX_PLAYERS + 1 ];

void LevyePortal_PlayerPostThink( CBasePlayer *pPlayer )
{
	if ( !pPlayer || !pPlayer->IsAlive() || pPlayer->IsObserver() || pPlayer->GetMoveType() == MOVETYPE_NOCLIP )
		return;

	int iPlayer = pPlayer->entindex();
	if ( iPlayer < 1 || iPlayer > MAX_PLAYERS )
		return;

	// A short pause after each trip, so the exit does not send them straight back.
	// (curtime starts over on a new map: a far future time is stale, not a pause.)
	float &flNext = s_flLevyeNextPortalTime[iPlayer];
	if ( gpGlobals->curtime < flNext && flNext - gpGlobals->curtime < 1.0f )
		return;

	for ( int i = 0; i < s_LevyePortals.Count(); i++ )
	{
		if ( s_LevyePortals[i]->TryTeleportPlayer( pPlayer ) )
		{
			flNext = gpGlobals->curtime + 0.1f;
			return;
		}
	}
}

void LevyePortal_AddToPVS( const unsigned char *pvs, int pvssize )
{
	// What is beyond a portal must reach the client to be seen through it, but only for
	// portals in the player's view: the rest would send everything around them for nothing.
	for ( int i = 0; i < s_LevyePortals.Count(); i++ )
	{
		CLevyePortal *pPortal = s_LevyePortals[i];
		CLevyePortal *pExit = pPortal->GetLinked();
		if ( !pExit )
			continue;

		Vector f;
		pPortal->GetBasis( &f, NULL, NULL );
		if ( !engine->CheckOriginInPVS( pPortal->GetAbsOrigin() + f * 8.0f, pvs, pvssize ) )
			continue;

		pExit->GetBasis( &f, NULL, NULL );
		engine->AddOriginToPVS( pExit->GetAbsOrigin() + f * 8.0f );
	}
}

#else // CLIENT_DLL

//-----------------------------------------------------------------------------
// Client: drawing the oval, and the view through it
//-----------------------------------------------------------------------------
ConVar levye_portal_view( "levye_portal_view", "1", FCVAR_ARCHIVE, "Show the other side through each portal (0: flat colour)" );
ConVar levye_portal_light( "levye_portal_light", "1", FCVAR_ARCHIVE, "Portals cast coloured light on their surroundings" );

#define LEVYE_PORTAL_VIEWS		2
#define LEVYE_PORTAL_LIGHT_RANGE	1024.0f
#define LEVYE_PORTAL_SEGMENTS	48

static const char *s_LevyePortalTextureNames[LEVYE_PORTAL_VIEWS] = { "_rt_LevyePortal0", "_rt_LevyePortal1" };
static const char *s_LevyePortalViewMaterialNames[LEVYE_PORTAL_VIEWS] = { "__levye_portal_view0", "__levye_portal_view1" };

static CTextureReference	s_LevyePortalTexture[LEVYE_PORTAL_VIEWS];
static CMaterialReference	s_LevyePortalViewMaterial[LEVYE_PORTAL_VIEWS];
static CMaterialReference	s_LevyePortalFillMaterial;
static CMaterialReference	s_LevyePortalRimMaterial;

// While a portal view is being drawn, portals in it are drawn flat and its exit is left out.
static bool				s_bLevyeDrawingPortalView = false;
static C_LevyePortal	*s_pLevyeViewExit = NULL;


//-----------------------------------------------------------------------------
// The two portal view textures, screen sized, made with the game's other render
// targets. HL2MP has no render target class of its own, so this one is it.
//-----------------------------------------------------------------------------
class CLevyeRenderTargets : public CBaseClientRenderTargets
{
	DECLARE_CLASS_GAMEROOT( CLevyeRenderTargets, CBaseClientRenderTargets );

public:
	virtual void InitClientRenderTargets( IMaterialSystem *pMaterialSystem, IMaterialSystemHardwareConfig *pHardwareConfig )
	{
		BaseClass::InitClientRenderTargets( pMaterialSystem, pHardwareConfig, 1024, 256 );

		for ( int i = 0; i < LEVYE_PORTAL_VIEWS; i++ )
		{
			s_LevyePortalTexture[i].Init( pMaterialSystem->CreateNamedRenderTargetTextureEx2(
				s_LevyePortalTextureNames[i],
				1, 1, RT_SIZE_FULL_FRAME_BUFFER,
				pMaterialSystem->GetBackBufferFormat(),
				MATERIAL_RT_DEPTH_SHARED,
				TEXTUREFLAGS_CLAMPS | TEXTUREFLAGS_CLAMPT,
				CREATERENDERTARGETFLAGS_HDR ) );
		}
	}

	virtual void ShutdownClientRenderTargets( void )
	{
		BaseClass::ShutdownClientRenderTargets();

		for ( int i = 0; i < LEVYE_PORTAL_VIEWS; i++ )
		{
			s_LevyePortalTexture[i].Shutdown();
		}
	}
};

static CLevyeRenderTargets s_LevyeRenderTargets;
EXPOSE_SINGLE_INTERFACE_GLOBALVAR( CLevyeRenderTargets, IClientRenderTargets,
	CLIENTRENDERTARGETS_INTERFACE_VERSION, s_LevyeRenderTargets );


static void LevyePortal_InitMaterials( void )
{
	if ( s_LevyePortalFillMaterial.IsValid() )
		return;

	KeyValues *pFill = new KeyValues( "UnlitGeneric" );
	pFill->SetInt( "$vertexcolor", 1 );
	pFill->SetInt( "$nocull", 1 );
	s_LevyePortalFillMaterial.Init( "__levye_portal_fill", pFill );

	KeyValues *pRim = new KeyValues( "UnlitGeneric" );
	pRim->SetInt( "$vertexcolor", 1 );
	pRim->SetInt( "$vertexalpha", 1 );
	pRim->SetInt( "$translucent", 1 );
	pRim->SetInt( "$additive", 1 );
	pRim->SetInt( "$nocull", 1 );
	s_LevyePortalRimMaterial.Init( "__levye_portal_rim", pRim );

	// The Portal shader maps its texture by screen position, so a texture drawn
	// with the main view's projection lines up with the oval wherever it is seen from.
	for ( int i = 0; i < LEVYE_PORTAL_VIEWS; i++ )
	{
		KeyValues *pView = new KeyValues( "Portal" );
		pView->SetString( "$basetexture", s_LevyePortalTextureNames[i] );
		pView->SetInt( "$nocull", 1 );
		s_LevyePortalViewMaterial[i].Init( s_LevyePortalViewMaterialNames[i], pView );
	}
}


void C_LevyePortal::OnDataChanged( DataUpdateType_t type )
{
	BaseClass::OnDataChanged( type );

	if ( type == DATA_UPDATE_CREATED )
	{
		SetNextClientThink( CLIENT_THINK_ALWAYS );
		UpdateVisibility();
	}
}

void C_LevyePortal::ClientThink( void )
{
	if ( !levye_portal_light.GetBool() )
		return;

	// The engine has only a few dynamic lights for everything: only portals near the camera get one.
	if ( GetAbsOrigin().DistToSqr( MainViewOrigin() ) > LEVYE_PORTAL_LIGHT_RANGE * LEVYE_PORTAL_LIGHT_RANGE )
		return;

	// A soft colored glow on the walls around it.
	float flGrow = clamp( ( gpGlobals->curtime - m_flOpenTime ) / LEVYE_PORTAL_OPEN_TIME, 0.0f, 1.0f );
	const color32 &color = s_LevyePortalColors[ m_nColorIndex ];

	Vector f;
	GetBasis( &f, NULL, NULL );

	dlight_t *pLight = effects->CL_AllocDlight( 0x0F000000 + entindex() );
	pLight->origin = GetAbsOrigin() + f * 24.0f;
	pLight->color.r = color.r;
	pLight->color.g = color.g;
	pLight->color.b = color.b;
	pLight->color.exponent = 1;
	pLight->radius = 150.0f * flGrow;
	pLight->die = gpGlobals->curtime + 0.1f;
	pLight->decay = 0.0f;
}

void C_LevyePortal::GetRenderBounds( Vector &mins, Vector &maxs )
{
	float flRadius = MAX( LEVYE_PORTAL_HALF_WIDTH, LEVYE_PORTAL_HALF_HEIGHT ) * 1.15f;
	mins.Init( -4.0f, -flRadius, -flRadius );
	maxs.Init( 8.0f, flRadius, flRadius );
}

static void LevyeVertex( CMeshBuilder &mb, const Vector &vecPos, const Vector &f, const Vector &r, const Vector &u,
	float s, float t, const color32 &color )
{
	mb.Position3fv( vecPos.Base() );
	mb.Normal3fv( f.Base() );
	mb.TangentS3fv( r.Base() );
	mb.TangentT3fv( u.Base() );
	mb.TexCoord2f( 0, s, t );
	mb.Color4ub( color.r, color.g, color.b, color.a );
	mb.AdvanceVertex();
}

int C_LevyePortal::DrawModel( int flags )
{
	// Not a solid thing: nothing to put in shadow or ambient occlusion depth.
	if ( flags & ( STUDIO_SHADOWDEPTHTEXTURE | STUDIO_SSAODEPTHTEXTURE ) )
		return 0;

	// The exit of the view being drawn sits on its clip plane: leave it out.
	if ( s_bLevyeDrawingPortalView && this == s_pLevyeViewExit )
		return 0;

	// Grows out of a point when it opens.
	float flGrow = clamp( ( gpGlobals->curtime - m_flOpenTime ) / LEVYE_PORTAL_OPEN_TIME, 0.0f, 1.0f );
	flGrow = 1.0f - ( 1.0f - flGrow ) * ( 1.0f - flGrow ) * ( 1.0f - flGrow );
	if ( flGrow <= 0.01f )
		return 0;

	LevyePortal_InitMaterials();

	Vector f, r, u;
	GetBasis( &f, &r, &u );
	Vector vecCenter = GetAbsOrigin() + f * 0.5f;
	float flHalfW = LEVYE_PORTAL_HALF_WIDTH * flGrow;
	float flHalfH = LEVYE_PORTAL_HALF_HEIGHT * flGrow;
	const color32 &color = s_LevyePortalColors[ m_nColorIndex ];

	bool bView = !s_bLevyeDrawingPortalView && m_iViewSlot >= 0 && GetLinked() != NULL && levye_portal_view.GetBool();

	CMatRenderContextPtr pRenderContext( materials );

	// Inside: the view through it, or a dark glow while it has no other end.
	color32 colorInner, colorEdge;
	if ( bView )
	{
		colorInner.r = colorInner.g = colorInner.b = colorInner.a = 255;
		colorEdge = colorInner;
	}
	else
	{
		colorInner.r = color.r / 10; colorInner.g = color.g / 10; colorInner.b = color.b / 10; colorInner.a = 255;
		colorEdge.r = color.r / 3; colorEdge.g = color.g / 3; colorEdge.b = color.b / 3; colorEdge.a = 255;
	}

	pRenderContext->Bind( bView ? (IMaterial *)s_LevyePortalViewMaterial[m_iViewSlot] : (IMaterial *)s_LevyePortalFillMaterial );
	IMesh *pMesh = pRenderContext->GetDynamicMesh();

	CMeshBuilder mb;
	mb.Begin( pMesh, MATERIAL_TRIANGLES, LEVYE_PORTAL_SEGMENTS );
	for ( int i = 0; i < LEVYE_PORTAL_SEGMENTS; i++ )
	{
		float a0 = i * ( 2.0f * M_PI_F / LEVYE_PORTAL_SEGMENTS );
		float a1 = ( i + 1 ) * ( 2.0f * M_PI_F / LEVYE_PORTAL_SEGMENTS );
		Vector e0 = vecCenter + r * ( cosf( a0 ) * flHalfW ) + u * ( sinf( a0 ) * flHalfH );
		Vector e1 = vecCenter + r * ( cosf( a1 ) * flHalfW ) + u * ( sinf( a1 ) * flHalfH );

		LevyeVertex( mb, vecCenter, f, r, u, 0.5f, 0.5f, colorInner );
		LevyeVertex( mb, e0, f, r, u, 0.5f + 0.5f * cosf( a0 ), 0.5f - 0.5f * sinf( a0 ), colorEdge );
		LevyeVertex( mb, e1, f, r, u, 0.5f + 0.5f * cosf( a1 ), 0.5f - 0.5f * sinf( a1 ), colorEdge );
	}
	mb.End();
	pMesh->Draw();

	// A glowing rim that swirls slowly around.
	pRenderContext->Bind( s_LevyePortalRimMaterial );
	pMesh = pRenderContext->GetDynamicMesh();

	static const float s_RimScale[3] = { 0.86f, 1.0f, 1.12f };
	Vector vecRimCenter = vecCenter + f * 0.1f;
	float flTime = gpGlobals->curtime;
	color32 colorClear = { 0, 0, 0, 0 };

	mb.Begin( pMesh, MATERIAL_QUADS, LEVYE_PORTAL_SEGMENTS * 2 );
	for ( int i = 0; i < LEVYE_PORTAL_SEGMENTS; i++ )
	{
		float a[2] = { i * ( 2.0f * M_PI_F / LEVYE_PORTAL_SEGMENTS ), ( i + 1 ) * ( 2.0f * M_PI_F / LEVYE_PORTAL_SEGMENTS ) };
		Vector p[2][3];
		color32 colorRim[2];
		for ( int k = 0; k < 2; k++ )
		{
			for ( int ring = 0; ring < 3; ring++ )
			{
				p[k][ring] = vecRimCenter
					+ r * ( cosf( a[k] ) * flHalfW * s_RimScale[ring] )
					+ u * ( sinf( a[k] ) * flHalfH * s_RimScale[ring] );
			}

			float flBright = 0.6f + 0.4f * sinf( a[k] * 3.0f + flTime * 4.0f );
			colorRim[k].r = (unsigned char)( color.r * flBright );
			colorRim[k].g = (unsigned char)( color.g * flBright );
			colorRim[k].b = (unsigned char)( color.b * flBright );
			colorRim[k].a = 255;
		}

		// Inner half: fades in toward the edge.
		LevyeVertex( mb, p[0][0], f, r, u, 0.0f, 0.0f, colorClear );
		LevyeVertex( mb, p[0][1], f, r, u, 0.0f, 1.0f, colorRim[0] );
		LevyeVertex( mb, p[1][1], f, r, u, 1.0f, 1.0f, colorRim[1] );
		LevyeVertex( mb, p[1][0], f, r, u, 1.0f, 0.0f, colorClear );

		// Outer half: fades out onto the wall.
		LevyeVertex( mb, p[0][1], f, r, u, 0.0f, 0.0f, colorRim[0] );
		LevyeVertex( mb, p[0][2], f, r, u, 0.0f, 1.0f, colorClear );
		LevyeVertex( mb, p[1][2], f, r, u, 1.0f, 1.0f, colorClear );
		LevyeVertex( mb, p[1][1], f, r, u, 1.0f, 0.0f, colorRim[1] );
	}
	mb.End();
	pMesh->Draw();

	return 1;
}


//-----------------------------------------------------------------------------
// Called from CViewRender::DrawMonitors, before the main view: renders what is
// seen through each portal near the camera into a view texture.
//-----------------------------------------------------------------------------
void LevyePortal_DrawToTextures( CViewRender *pViewRender, const CViewSetup &mainView )
{
	for ( int i = 0; i < s_LevyePortals.Count(); i++ )
	{
		s_LevyePortals[i]->m_iViewSlot = -1;
	}

	if ( !levye_portal_view.GetBool() || !s_LevyePortalTexture[0].IsValid() )
		return;

	LevyePortal_InitMaterials();

	Vector vecViewFwd, vecViewRight, vecViewUp;
	AngleVectors( mainView.angles, &vecViewFwd, &vecViewRight, &vecViewUp );

	// The nearest linked portals the camera is in front of, one per texture.
	C_LevyePortal *pPick[LEVYE_PORTAL_VIEWS] = {};
	float flPickDist[LEVYE_PORTAL_VIEWS] = {};
	for ( int i = 0; i < s_LevyePortals.Count(); i++ )
	{
		C_LevyePortal *pPortal = s_LevyePortals[i];
		if ( pPortal->IsDormant() || !pPortal->GetLinked() )
			continue;

		Vector f;
		pPortal->GetBasis( &f, NULL, NULL );
		Vector vecToEye = mainView.origin - pPortal->GetAbsOrigin();
		if ( DotProduct( vecToEye, f ) < 0.5f )
			continue;	// behind it
		if ( DotProduct( -vecToEye, vecViewFwd ) < -LEVYE_PORTAL_HALF_HEIGHT * 1.2f )
			continue;	// all of it behind the camera

		float flDist = vecToEye.Length();
		for ( int j = 0; j < LEVYE_PORTAL_VIEWS; j++ )
		{
			if ( !pPick[j] || flDist < flPickDist[j] )
			{
				for ( int k = LEVYE_PORTAL_VIEWS - 1; k > j; k-- )
				{
					pPick[k] = pPick[k - 1];
					flPickDist[k] = flPickDist[k - 1];
				}
				pPick[j] = pPortal;
				flPickDist[j] = flDist;
				break;
			}
		}
	}

	for ( int i = 0; i < LEVYE_PORTAL_VIEWS; i++ )
	{
		C_LevyePortal *pPortal = pPick[i];
		if ( !pPortal )
			continue;

		C_LevyePortal *pExit = pPortal->GetLinked();

		// The camera carried through the portal: it ends up behind the exit, looking out of it.
		CViewSetup view = mainView;
		view.x = 0;
		view.y = 0;
		view.origin = pPortal->TransformPoint( mainView.origin );
		VectorAngles( pPortal->TransformDir( vecViewFwd ), pPortal->TransformDir( vecViewUp ), view.angles );

		Vector f2;
		pExit->GetBasis( &f2, NULL, NULL );

		// See the world from just in front of the exit, not from inside its wall...
		ViewCustomVisibility_t vis;
		vis.AddVisOrigin( pExit->GetAbsOrigin() + f2 * 8.0f );

		// ...and cut away everything behind the exit's surface, the wall itself included.
		float flClipPlane[4] = { f2.x, f2.y, f2.z, DotProduct( f2, pExit->GetAbsOrigin() ) - 0.5f };

		s_bLevyeDrawingPortalView = true;
		s_pLevyeViewExit = pExit;
		pViewRender->DrawLevyePortalView( s_LevyePortalTexture[i], view, &vis, flClipPlane );
		s_bLevyeDrawingPortalView = false;
		s_pLevyeViewExit = NULL;

		pPortal->m_iViewSlot = i;
	}
}

#endif // CLIENT_DLL
