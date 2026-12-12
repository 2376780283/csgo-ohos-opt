#include "cbase.h"
#include "csgo_touch_hud.h"
#include "usercmd.h"
#include "in_buttons.h"
#include "panorama/csgo_panorama.h"
#include "appframework/ilaunchermgr.h"
#include "IGameUIFuncs.h"
#include "gameui_interface.h"
#include "inputsystem/ButtonCode.h"
#include "tier0/memdbgon.h"

using namespace panorama;
namespace
{
ConVar cl_touch_layout( "cl_touch_layout", "", FCVAR_ARCHIVE, "Touch HUD normalized x/y pairs." );
ConVar cl_touch_edit_mode( "cl_touch_edit_mode", "0", FCVAR_NONE, "Touch layout editor state." );
ConVar cl_touch_sizes( "cl_touch_sizes", "", FCVAR_ARCHIVE, "Touch HUD normalized width/height pairs." );
ConVar cl_touch_reset( "cl_touch_reset", "0", FCVAR_NONE, "Touch HUD is resetting to default layout." );
char s_originalLayout[2048] = {};
char s_originalSizes[2048] = {};
void GetControlSize( int control, float &w, float &h );
int LayoutIndex( int control ) { return control <= 0 ? control : control - 1; }
int ControlForLayoutIndex( int index ) { return index == 0 ? 0 : index + 1; }
void GetControlPosition( int control, float &x, float &y )
{
    const int index = LayoutIndex( control );
    x = kTouchHudControls[index].x; y = kTouchHudControls[index].y;
    const char *cursor = cl_touch_layout.GetString();
    for ( int i = 0; i <= index; ++i )
    {
        float px, py; int consumed = 0;
        if ( sscanf( cursor, "%f %f %n", &px, &py, &consumed ) != 2 || consumed <= 0 ) return;
        if ( !( px >= 0 && px <= 1 && py >= 0 && py <= 1 ) ) return;
        cursor += consumed;
        if ( i == index )
        {
            float w, h; GetControlSize( control, w, h );
            x = Clamp( px, 0.f, 1.f - w ); y = Clamp( py, 0.f, 1.f - h );
        }
    }
}
void GetControlSize( int control, float &w, float &h )
{
    const int index = LayoutIndex( control );
    w = kTouchHudControls[index].w; h = kTouchHudControls[index].h;
    const char *cursor = cl_touch_sizes.GetString();
    for ( int i = 0; i <= index; ++i )
    {
        float sw, sh; int consumed = 0;
        if ( sscanf( cursor, "%f %f %n", &sw, &sh, &consumed ) != 2 || consumed <= 0 ) return;
        if ( sw < .04f || sh < .04f || sw > 1.f || sh > 1.f ) return;
        cursor += consumed;
        if ( i == index ) { w = sw; h = sh; }
    }
}
void SetControlPosition( int control, float x, float y )
{
    char layout[2048] = {};
    for ( int i = 0; i < ARRAYSIZE(kTouchHudControls); ++i )
    {
        const int item = ControlForLayoutIndex( i );
        float px, py; GetControlPosition( item, px, py );
        if ( item == control ) { float w, h; GetControlSize( item, w, h ); px = Clamp( x, 0.f, 1.f - w ); py = Clamp( y, 0.f, 1.f - h ); }
        char pair[64]; V_snprintf( pair, sizeof(pair), "%.5f %.5f ", px, py );
        V_strncat( layout, pair, sizeof(layout) );
    }
    cl_touch_layout.SetValue( layout );
}
void SaveControlSize( int control, float w, float h )
{
    char sizes[2048] = {};
    for ( int i = 0; i < ARRAYSIZE(kTouchHudControls); ++i )
    {
        const int item = ControlForLayoutIndex( i );
        float width, height; GetControlSize( item, width, height );
        if ( item == control ) { width = w; height = h; }
        char pair[64]; V_snprintf( pair, sizeof(pair), "%.5f %.5f ", width, height );
        V_strncat( sizes, pair, sizeof(sizes) );
    }
    cl_touch_sizes.SetValue( sizes );
}
CCSGO_TouchHud *s_touchHud = NULL;
IMobileInputSource *s_mobileInput = NULL;
unsigned int ButtonForControl( int control )
{
    static const unsigned int buttons[] = { 0, IN_ATTACK, IN_ATTACK2, IN_JUMP, IN_USE, IN_RELOAD };
    return control >= 0 && control < ARRAYSIZE(buttons) ? buttons[control] : 0;
}
}
REGISTER_PANEL2D_FACTORY( CCSGO_TouchHud, CSGOTouchHud );

void MobileTouchInitialize( CreateInterfaceFn factory )
{
#if defined( ANDROID )
    ILauncherMgr *launcher = factory ? static_cast<ILauncherMgr *>( factory( SDLMGR_INTERFACE_VERSION, NULL ) ) : NULL;
    s_mobileInput = launcher ? static_cast<IMobileInputSource *>( launcher->QueryInterface( MOBILE_INPUT_INTERFACE_VERSION ) ) : NULL;
    if ( s_touchHud ) s_touchHud->SetInputSource( s_mobileInput );
#else
    (void)factory;
#endif
}
void MobileTouchFrame() { if ( s_touchHud ) s_touchHud->Frame(); }
void MobileTouchMove( CUserCmd *cmd ) { if ( s_touchHud ) s_touchHud->Move( cmd ); }
unsigned int MobileTouchButtons() { return s_touchHud ? s_touchHud->Buttons() : 0; }

CCSGO_TouchHud::CCSGO_TouchHud( CPanel2D *parent, const char *id )
    : CPanel2D( parent, id ), m_input( s_mobileInput ), m_buttons( 0 ), m_moveX( 0 ), m_moveY( 0 ),
      m_lookX( 0 ), m_lookY( 0 ), m_enabled( false ), m_layoutLoaded( false ), m_editing( false ), m_skipModeReset( false )
{
    memset( m_fingers, 0, sizeof( m_fingers ) );
    memset( m_buttonRefs, 0, sizeof( m_buttonRefs ) );
    memset( m_releaseCommands, 0, sizeof(m_releaseCommands) );
    m_editSelection.moveFinger = m_editSelection.resizeFinger = -1;
    m_editSelection.control = CONTROL_NONE;
    s_touchHud = this;
    m_layoutLoaded = BLoadLayout( "file://{resources}/layout/hud/touch_controls.xml" );
    if ( !m_layoutLoaded ) Warning( "Touch HUD: failed to load touch_controls.xml; gameplay touch disabled\n" );
}
CCSGO_TouchHud::~CCSGO_TouchHud()
{
    ClearTouches();
    SetGameMode( false );
    if ( s_touchHud == this ) s_touchHud = NULL;
}
void CCSGO_TouchHud::ActivateControl( int control )
{
    if ( control < CONTROL_FIRE || control >= CONTROL_COUNT || ( control >= CONTROL_EDIT && control <= CONTROL_RESET ) ) return;
    if ( control == CONTROL_ESC )
    {
        // Physical Escape is special-cased in engine key handling; executing its
        // cancelselect binding alone does not reproduce opening the pause UI.
        engine->ClientCmd_Unrestricted( "gameui_activate" );
        return;
    }
    const int action = control == CONTROL_MOUSE1 ? CONTROL_FIRE : control == CONTROL_MOUSE2 ? CONTROL_AIM : control;
    if ( action <= CONTROL_RELOAD || action == CONTROL_CTRL )
    {
        const int ref = action == CONTROL_CTRL ? 5 : action - CONTROL_FIRE;
        ++m_buttonRefs[ref];
        m_buttons |= action == CONTROL_CTRL ? IN_DUCK : ButtonForControl( action );
        return;
    }
    if ( m_releaseCommands[control][0] ) return;
    static const ButtonCode_t keys[] = { ::KEY_B, ::KEY_ESCAPE, ::KEY_LCONTROL, ::KEY_C, ::KEY_Q, ::KEY_U, ::KEY_TAB, ::KEY_T, ::KEY_L, ::KEY_M };
    static const char *defaults[] = { "buymenu", "cancelselect", "+duck", "radio3", "lastinv", "messagemode2", "+showscores", "+spray_menu", "", "teammenu" };
    const bool number = control >= CONTROL_1;
    const int index = number ? control - CONTROL_1 : control - CONTROL_BUY;
    static const ButtonCode_t numberKeys[] = { ::KEY_1, ::KEY_2, ::KEY_3, ::KEY_4, ::KEY_5, ::KEY_6, ::KEY_7, ::KEY_8 };
    static const char *slots[] = { "slot1", "slot2", "slot3", "slot4", "slot5", "slot6", "slot7", "slot8" };
    const char *binding = engine->Key_BindingForKey( number ? numberKeys[index] : keys[index] );
    if ( !binding || !binding[0] ) binding = number ? slots[index] : defaults[index];
    if ( !binding[0] ) return; // L has no default binding; do not invent an action.
    if ( binding[0] == '+' )
    {
        // Store the matching release at press time, even if the binding changes.
        V_strncpy( m_releaseCommands[control], binding, sizeof(m_releaseCommands[control]) );
        m_releaseCommands[control][0] = '-';
    }
    engine->ClientCmd_Unrestricted( binding );
}
void CCSGO_TouchHud::ReleaseControl( int control )
{
    if ( control < CONTROL_FIRE || control >= CONTROL_COUNT || ( control >= CONTROL_EDIT && control <= CONTROL_RESET ) ) return;
    const int action = control == CONTROL_MOUSE1 ? CONTROL_FIRE : control == CONTROL_MOUSE2 ? CONTROL_AIM : control;
    if ( action <= CONTROL_RELOAD || action == CONTROL_CTRL )
    {
        const int ref = action == CONTROL_CTRL ? 5 : action - CONTROL_FIRE;
        if ( m_buttonRefs[ref] > 0 && --m_buttonRefs[ref] == 0 )
            m_buttons &= ~( action == CONTROL_CTRL ? IN_DUCK : ButtonForControl( action ) );
    }
    if ( m_releaseCommands[control][0] )
    {
        engine->ClientCmd_Unrestricted( m_releaseCommands[control] );
        m_releaseCommands[control][0] = '\0';
    }
}
void CCSGO_TouchHud::ClearTouches()
{
    for ( int i = 0; i < CONTROL_COUNT; ++i ) ReleaseControl( i );
    memset( m_fingers, 0, sizeof( m_fingers ) );
    memset( m_buttonRefs, 0, sizeof( m_buttonRefs ) );
    m_buttons = 0;
    m_moveX = m_moveY = m_lookX = m_lookY = 0;
}
void CCSGO_TouchHud::SetGameMode( bool enabled )
{
    const bool changed = m_enabled != enabled;
    if ( changed )
    {
        if ( enabled ) ClearTouches();
        else
        {
            // Keep finger ownership for +showscores/+spray_menu until UP in UI
            // mode, but immediately suppress movement, attack and crouch.
            m_buttons = 0;
            memset( m_buttonRefs, 0, sizeof(m_buttonRefs) );
            m_moveX = m_moveY = m_lookX = m_lookY = 0;
        }
        if ( !enabled && m_editing )
        {
            cl_touch_layout.SetValue( s_originalLayout );
            cl_touch_sizes.SetValue( s_originalSizes );
            m_editing = false;
            cl_touch_edit_mode.SetValue( 0 );
        }
        m_enabled = enabled;
    }
    // Other UI lifecycle callbacks can change the source mode independently.
    // Reconcile every frame; SetTouchMode is itself idempotent.
    if ( m_input )
    {
        if ( changed ) m_skipModeReset = true;
        m_input->SetTouchMode( enabled ? MOBILE_TOUCH_GAME : MOBILE_TOUCH_UI );
    }
}
int CCSGO_TouchHud::HitControl( float x, float y ) const
{
    // Editor tools remain reachable even if a dragged gameplay key overlaps them.
    for ( int i = CONTROL_EDIT; i <= ( m_editing ? CONTROL_RESET : CONTROL_EDIT ); ++i )
    {
        float px, py, w, h; GetControlPosition( i, px, py ); GetControlSize( i, w, h );
        if ( x >= px && x <= px + w && y >= py && y <= py + h ) return i;
    }
    for ( int i = CONTROL_COUNT - 1; i >= 0; --i )
    {
        if ( i == CONTROL_FIRE || ( !m_editing && ( i == CONTROL_SAVE || i == CONTROL_RESET ) ) ) continue;
        float px, py, w, h; GetControlPosition( i, px, py ); GetControlSize( i, w, h );
        if ( x >= px && x <= px + w && y >= py && y <= py + h ) return i;
    }
    return CONTROL_LOOK;
}
void CCSGO_TouchHud::UpdateAxes()
{
    m_moveX = m_moveY = 0;
    for ( int i = 0; i < ARRAYSIZE(m_fingers); ++i )
    {
        const FingerState &f = m_fingers[i];
        if ( f.active && f.control == CONTROL_MOVE )
        {
            float x, y; GetControlPosition( CONTROL_MOVE, x, y );
            m_moveX = Clamp( (f.x - x - .14f) * 5.f, -1.f, 1.f );
            m_moveY = Clamp( (y + .18f - f.y) * 5.f, -1.f, 1.f );
            break;
        }
    }
}
void CCSGO_TouchHud::Frame()
{
    // Team select, buy menu, scoreboard and popups use Panorama captures even
    // while IsInGame() remains true. Never interpret their touches as gameplay.
    const bool uiMouse = gameuifuncs &&
        ( gameuifuncs->PanoramaDeniesInputToGame( k_EGameInputUIEnableMouseCursor ) ||
          gameuifuncs->PanoramaDeniesInputToGame( k_EGameInputDenyGameMouseMovement ) );
    const bool gameplay = engine->IsInGame() && !engine->IsLevelMainMenuBackground() &&
        GameUI().GetGameUIState() == CSGO_GAME_UI_STATE_INGAME && !uiMouse && m_layoutLoaded;
    SetGameMode( gameplay );
    SetVisible( gameplay );
    if ( !m_input ) return;
    if ( !gameplay )
    {
        if ( !engine->IsInGame() || engine->IsLevelMainMenuBackground() ) ClearTouches();
        // Raw events are also queued in UI mode. Only release owned held keys;
        // SDL independently forwards these touches as Panorama mouse events.
        MobileTouchEvent pending[64];
        const int count = m_input->ReadTouches( pending, ARRAYSIZE(pending) );
        for ( int i = 0; i < count; ++i )
        {
            if ( pending[i].type == MOBILE_TOUCH_RESET )
            {
                if ( m_skipModeReset ) m_skipModeReset = false;
                else ClearTouches();
                continue;
            }
            if ( pending[i].type != MOBILE_TOUCH_UP && pending[i].type != MOBILE_TOUCH_CANCEL ) continue;
            for ( int n = 0; n < ARRAYSIZE(m_fingers); ++n )
                if ( m_fingers[n].active && m_fingers[n].id == pending[i].finger )
                {
                    ReleaseControl( m_fingers[n].control );
                    memset( &m_fingers[n], 0, sizeof(m_fingers[n]) );
                }
        }
        return;
    }

    MobileTouchEvent events[64];
    const int count = m_input->ReadTouches( events, ARRAYSIZE(events) );
    for ( int i = 0; i < count; ++i )
    {
        const MobileTouchEvent &e = events[i];
        if ( e.type == MOBILE_TOUCH_RESET )
        {
            m_skipModeReset = false;
            ClearTouches();
            continue;
        }
        FingerState *f = NULL;
        for ( int n = 0; n < ARRAYSIZE(m_fingers); ++n )
            if ( m_fingers[n].active && m_fingers[n].id == e.finger ) { f = &m_fingers[n]; break; }

        if ( e.type == MOBILE_TOUCH_DOWN )
        {
            if ( f ) continue;
            for ( int n = 0; n < ARRAYSIZE(m_fingers); ++n )
                if ( !m_fingers[n].active ) { f = &m_fingers[n]; break; }
            if ( !f ) continue;
            f->active = true;
            f->id = e.finger;
            f->x = e.x;
            f->y = e.y;
            f->control = HitControl( e.x, e.y );
            if ( m_editing && m_enabled && m_editSelection.moveFinger >= 0 && m_editSelection.control >= 0 )
            {
                // While editing, any new finger belongs to the selected control
                // and acts as the resize handle, even when the control has moved
                // away from the original down point.
                f->control = m_editSelection.control;
            }
            // One owner per key prevents a second finger releasing another's hold.
            for ( int n = 0; n < ARRAYSIZE(m_fingers); ++n )
                if ( &m_fingers[n] != f && m_fingers[n].active && m_fingers[n].control == f->control && f->control >= 0 && !m_editing )
                { memset( f, 0, sizeof(*f) ); f = NULL; break; }
            if ( !f ) continue;
            if ( f->control >= CONTROL_EDIT && f->control <= CONTROL_RESET )
            {
                const int control = f->control;
                ClearTouches();
                if ( control == CONTROL_EDIT )
                {
                    if ( m_editing )
                    {
                        cl_touch_layout.SetValue( s_originalLayout );
                        cl_touch_sizes.SetValue( s_originalSizes );
                    }
                    else
                    {
                        V_strncpy( s_originalLayout, cl_touch_layout.GetString(), sizeof(s_originalLayout) );
                        V_strncpy( s_originalSizes, cl_touch_sizes.GetString(), sizeof(s_originalSizes) );
                    }
                    m_editing = !m_editing;
                    m_editSelection.moveFinger = m_editSelection.resizeFinger = -1;
                    m_editSelection.control = CONTROL_NONE;
                }
                else if ( control == CONTROL_RESET ) { cl_touch_layout.SetValue( "" ); cl_touch_sizes.SetValue( "" ); cl_touch_reset.SetValue( 1 ); }
                else if ( control == CONTROL_SAVE ) { m_editing = false; engine->ClientCmd_Unrestricted( "host_writeconfig" ); }
                cl_touch_edit_mode.SetValue( m_editing ? 1 : 0 );
                continue;
            }
            if ( m_editing && f->control >= 0 && f->control != CONTROL_FIRE && ( f->control < CONTROL_EDIT || f->control >= CONTROL_1 ) )
            {
                float x, y; GetControlPosition( f->control, x, y );
                m_editSelection.control = f->control;
                m_editSelection.x = x; m_editSelection.y = y;
                GetControlSize( f->control, m_editSelection.w, m_editSelection.h );
                if ( m_editSelection.moveFinger < 0 ) m_editSelection.moveFinger = e.finger;
                else if ( m_editSelection.resizeFinger < 0 ) m_editSelection.resizeFinger = e.finger;
            }
            else if ( !m_editing ) ActivateControl( f->control );
        }
        if ( !f ) continue;
        if ( e.type == MOBILE_TOUCH_MOVE )
        {
            const float dx = e.x - f->x;
            const float dy = e.y - f->y;
            if ( m_editing && f->control == m_editSelection.control && e.finger == m_editSelection.moveFinger )
            {
                m_editSelection.x = Clamp( m_editSelection.x + dx, 0.f, 1.f - m_editSelection.w );
                m_editSelection.y = Clamp( m_editSelection.y + dy, 0.f, 1.f - m_editSelection.h );
                SetControlPosition( f->control, m_editSelection.x, m_editSelection.y );
            }
            else if ( m_editing && f->control == m_editSelection.control && e.finger == m_editSelection.resizeFinger )
            {
                m_editSelection.w = Clamp( m_editSelection.w + dx, .04f, 1.f - m_editSelection.x );
                m_editSelection.h = Clamp( m_editSelection.h + dy, .04f, 1.f - m_editSelection.y );
                SaveControlSize( f->control, m_editSelection.w, m_editSelection.h );
            }
            else if ( !m_editing && ( f->control == CONTROL_LOOK || f->control == CONTROL_AIM ) )
            {
                m_lookX += dx;
                m_lookY += dy;
            }
            f->x = e.x;
            f->y = e.y;
        }
        if ( e.type == MOBILE_TOUCH_UP || e.type == MOBILE_TOUCH_CANCEL )
        {
            if ( m_editing && f->control == m_editSelection.control )
            {
                if ( e.finger == m_editSelection.moveFinger )
                {
                    m_editSelection.moveFinger = -1;
                    m_editSelection.x = Clamp( m_editSelection.x, 0.f, 1.f - m_editSelection.w );
                    m_editSelection.y = Clamp( m_editSelection.y, 0.f, 1.f - m_editSelection.h );
                    const float gridX = 1.f / 50.f;
                    int screenW, screenH; engine->GetScreenSize( screenW, screenH );
                    const float gridY = gridX * (float)screenW / Max( screenH, 1 );
                    m_editSelection.x = Clamp( floorf( m_editSelection.x / gridX + .5f ) * gridX, 0.f, 1.f - m_editSelection.w );
                    m_editSelection.y = Clamp( floorf( m_editSelection.y / gridY + .5f ) * gridY, 0.f, 1.f - m_editSelection.h );
                    SetControlPosition( f->control, m_editSelection.x, m_editSelection.y );
                }
                if ( e.finger == m_editSelection.resizeFinger )
                {
                    m_editSelection.resizeFinger = -1;
                    const float gridX = 1.f / 50.f;
                    int screenW, screenH; engine->GetScreenSize( screenW, screenH );
                    const float gridY = gridX * (float)screenW / Max( screenH, 1 );
                    m_editSelection.w = Clamp( floorf( m_editSelection.w / gridX + .5f ) * gridX, 2.f * gridX, 1.f - m_editSelection.x );
                    m_editSelection.h = Clamp( floorf( m_editSelection.h / gridY + .5f ) * gridY, 2.f * gridY, 1.f - m_editSelection.y );
                    if ( m_editSelection.w < 2.f * gridX ) m_editSelection.w = Clamp( 2.f * gridX, 0.f, 1.f - m_editSelection.x );
                    if ( m_editSelection.h < 2.f * gridY ) m_editSelection.h = Clamp( 2.f * gridY, 0.f, 1.f - m_editSelection.y );
                    SaveControlSize( f->control, m_editSelection.w, m_editSelection.h );
                }
                if ( m_editSelection.moveFinger < 0 && m_editSelection.resizeFinger < 0 ) m_editSelection.control = CONTROL_NONE;
            }
            else if ( !m_editing ) ReleaseControl( f->control );
            memset( f, 0, sizeof( *f ) );
        }
    }
    // DOWN and MOVE must update the stick too, not just finger release.
    if ( !m_editing ) UpdateAxes();
}
void CCSGO_TouchHud::Move( CUserCmd *cmd )
{
    if ( !m_enabled || m_editing || !cmd ) return;
    QAngle angles;
    engine->GetViewAngles( angles );
    angles[YAW] -= m_lookX * 240.f;
    angles[PITCH] = Clamp( angles[PITCH] + m_lookY * 240.f, -89.f, 89.f );
    cmd->viewangles[YAW] = angles[YAW];
    cmd->viewangles[PITCH] = angles[PITCH];
    engine->SetViewAngles( angles );
    cmd->sidemove += m_moveX * 450.f;
    cmd->forwardmove += m_moveY * 450.f;
    m_lookX = m_lookY = 0;
}
