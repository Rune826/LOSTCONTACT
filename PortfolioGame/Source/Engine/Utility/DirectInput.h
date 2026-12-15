//! @file DirectInput.h
//! @brief DirectInput 8からキーボード・マウスの生の状態を読むDirectInput

#pragma once
//! 使うDirectInputの版（DirectInput8）。
#define DIRECTINPUT_VERSION 0x0800	// Directinput8
#include	<dinput.h>

#pragma comment(lib,"dinput8.lib")
#pragma comment(lib,"dxguid.lib")

namespace Engine {
	//! DirectInput 8からKeyboard・Mouseの生状態を取得する低水準入力クラス。
	//! @detail ゲーム向けのTrigger・Release・保持時間への変換はInputManagerが担当する。
	class DirectInput {
	private:
		LPDIRECTINPUT8			m_dinput{};				//!< DirectInput8オブジェクト
		LPDIRECTINPUTDEVICE8	m_dikeyboard{};			//!< キーボードデバイス
		LPDIRECTINPUTDEVICE8	m_dimouse{};			//!< マウスデバイス
		char					m_keybuffer[256]{};		//!< 今回取得したキーボード状態。
		char					m_oldkeybuffer[256]{};	//!< 前回の入力キーボードバッファ
		DIMOUSESTATE2			m_MouseState{};			//!< マウスの状態
		DIMOUSESTATE2			m_MouseStateTrigger{};	//!< マウスのボタンが押された瞬間の状態（rgbButtonsだけを使う）
		POINT					m_MousePoint{};			//!< マウス座標（クライアント領域の座標）
		int						m_width{};				//!< マウスのＸ座標最大
		int						m_height{};				//!< マウスのＹ座標最大
		HWND					m_hwnd{};				//!< 入力を受け取る窓
		DirectInput() :m_dinput(nullptr), m_dikeyboard(nullptr), m_dimouse(nullptr) {}	// コンストラクタ
	public:
		// コピーコンストラクタと代入演算子を削除
		DirectInput(const DirectInput&) = delete;
		DirectInput& operator=(const DirectInput&) = delete;
		// ムーブコンストラクタとムーブ代入演算子を削除
		DirectInput(DirectInput&&) = delete;
		DirectInput& operator=(DirectInput&&) = delete;

		//! シングルトンのインスタンスを返す。
		//! @return ただ1つのインスタンス
		static DirectInput& Instance() {
			static DirectInput Instance;
			return Instance;
		}

		//! Uninitを呼んで、デバイスを解放する。
		~DirectInput() {
			Uninit();
		}

		//! DirectInputを初期化し、キーボードとマウスのデバイスを作る。
		//! @param [in] hInst  インスタンス値
		//! @param [in] hwnd   ウインドウハンドル値
		//! @param [in] width  マウスのＸ座標最大
		//! @param [in] height マウスのＹ座標最大
		//! @retval true  初期化成功
		//! @retval false 初期化失敗
		bool Init(HINSTANCE hInst, HWND hwnd, int width, int height) {
			// Foreground時だけ取得する非占有Deviceを作り、他アプリの入力を妨げないようにする。
			HRESULT	hr;
			hr = DirectInput8Create(hInst, DIRECTINPUT_VERSION, IID_IDirectInput8, (void**)&m_dinput, NULL);
			if (FAILED(hr)) {
				return false;
			}

			// キーボードデバイス生成
			hr = m_dinput->CreateDevice(GUID_SysKeyboard, &m_dikeyboard, NULL);
			if (FAILED(hr)) {
				return false;
			}

			// データフォーマットの設定
			hr = m_dikeyboard->SetDataFormat(&c_dfDIKeyboard);
			if (FAILED(hr)) {
				return false;
			}

			// 協調レベルの設定
			hr = m_dikeyboard->SetCooperativeLevel(hwnd, DISCL_FOREGROUND | DISCL_NONEXCLUSIVE);
			if (FAILED(hr)) {
				return false;
			}

			// マウスデバイス生成
			hr = m_dinput->CreateDevice(GUID_SysMouse, &m_dimouse, NULL);
			if (FAILED(hr)) {
				return false;
			}

			// データフォーマットの設定
			hr = m_dimouse->SetDataFormat(&c_dfDIMouse2);
			if (FAILED(hr)) {
				return false;
			}

			// 協調レベルの設定
			hr = m_dimouse->SetCooperativeLevel(hwnd, DISCL_FOREGROUND | DISCL_NONEXCLUSIVE);
			if (FAILED(hr)) {
				return false;
			}

			// デバイスの設定
			DIPROPDWORD diprop;
			diprop.diph.dwSize = sizeof(diprop);
			diprop.diph.dwHeaderSize = sizeof(diprop.diph);
			diprop.diph.dwObj = 0;
			diprop.diph.dwHow = DIPH_DEVICE;
			diprop.dwData = DIPROPAXISMODE_REL;							// 相対値モード
			m_dimouse->SetProperty(DIPROP_AXISMODE, &diprop.diph);		// 軸モードの設定

			// 相対値では移動方向を符号付きのlX/lYで受け取るため、
			// 画面座標用の0以上の範囲制限は設定しない。

			m_hwnd = hwnd;

			m_height = height;
			m_width = width;

			return true;
		}

		//! マウスの状態（ボタン・移動量・カーソル位置）を読む。
		//! @detail 読めなかった時は、入力なしとして扱う。
		void GetMouseState() {
			// 取得失敗時に前フレームの移動量を使い続けないよう、
			// 今回取得する状態はゼロ初期化した一時変数へ格納する。
			const DIMOUSESTATE2 mouseStateOld = m_MouseState;
			DIMOUSESTATE2 mouseStateCurrent{};
			m_MouseStateTrigger = {};

			GetCursorPos(&m_MousePoint);
			ScreenToClient(m_hwnd, &m_MousePoint);

			if (!m_dimouse) {
				m_MouseState = {};
				return;
			}

			// デバイスの認識
			m_dimouse->Acquire();

			const HRESULT hr =
				m_dimouse->GetDeviceState(sizeof(mouseStateCurrent), &mouseStateCurrent);
			if (SUCCEEDED(hr)) {
				m_MouseState = mouseStateCurrent;
				for (int cnt = 0; cnt < 8; ++cnt) {
					m_MouseStateTrigger.rgbButtons[cnt] =
						((mouseStateOld.rgbButtons[cnt] ^ m_MouseState.rgbButtons[cnt]) &
							m_MouseState.rgbButtons[cnt]);
				}
			}
			else {
				// 非アクティブ時などは入力なしとして扱い、古い相対移動量を残さない。
				m_MouseState = {};
				if (hr == DIERR_INPUTLOST || hr == DIERR_NOTACQUIRED) {
					// デバイスの認識
					m_dimouse->Acquire();
				}
			}
		}

		//! マウスのＸ座標を返す。
		//! @return マウスのＸ座標（クライアント領域の座標）
		int GetMousePosX() const {
			return m_MousePoint.x;
		}

		//! マウスのＹ座標を返す。
		//! @return マウスのＹ座標（クライアント領域の座標）
		int GetMousePosY() const {
			return m_MousePoint.y;
		}

		//! マウスの1フレームのＸ方向の相対移動量を返す。
		//! @return Ｘ方向の相対移動量
		LONG GetMouseDeltaX() const noexcept {
			return m_MouseState.lX;
		}

		//! マウスの1フレームのＹ方向の相対移動量を返す。
		//! @return Ｙ方向の相対移動量
		LONG GetMouseDeltaY() const noexcept {
			return m_MouseState.lY;
		}

		//! ホイールの1フレームの回転量を返す。
		//! @return 回転量（奥へ回すと正。1刻みは WHEEL_DELTA = 120）
		LONG GetMouseWheelDelta() const noexcept {
			return m_MouseState.lZ;
		}

		//! カーソル再配置に伴う移動量を捨て、次フレームへ持ち越さない。
		void ClearMouseDelta() noexcept {
			m_MouseState.lX = 0;
			m_MouseState.lY = 0;
			m_MouseState.lZ = 0;
		}

		//! マウスの左ボタンが押されているかを返す。
		//! @retval true  押されている
		//! @retval false 押されていない
		bool GetMouseLButtonCheck() const {
			if (m_MouseState.rgbButtons[0] & 0x80) {
				return true;
			}
			else {
				return false;
			}
		}

		//! マウスの右ボタンが押されているかを返す。
		//! @retval true  押されている
		//! @retval false 押されていない
		bool GetMouseRButtonCheck() const {
			if (m_MouseState.rgbButtons[1] & 0x80) {
				return true;
			}
			else {
				return false;
			}
		}

		//! マウスの中央ボタンが押されているかを返す。
		//! @retval true  押されている
		//! @retval false 押されていない
		bool GetMouseCButtonCheck() const {
			if (m_MouseState.rgbButtons[2] & 0x80) {
				return true;
			}
			else {
				return false;
			}
		}

		//! マウスの左ボタンが、このフレームで押されたかを返す（トリガー）。
		//! @retval true  このフレームで押された
		//! @retval false 押されていない・前のフレームから押したまま
		bool GetMouseLButtonTrigger() const {
			if (m_MouseStateTrigger.rgbButtons[0] & 0x80) {
				return true;
			}
			else {
				return false;
			}
		}

		//! マウスの右ボタンが、このフレームで押されたかを返す（トリガー）。
		//! @retval true  このフレームで押された
		//! @retval false 押されていない・前のフレームから押したまま
		bool GetMouseRButtonTrigger() const {
			if (m_MouseStateTrigger.rgbButtons[1] & 0x80) {
				return true;
			}
			else {
				return false;
			}
		}

		//! マウスの中央ボタンが、このフレームで押されたかを返す（トリガー）。
		//! @retval true  このフレームで押された
		//! @retval false 押されていない・前のフレームから押したまま
		bool GetMouseCButtonTrigger() const {
			if (m_MouseStateTrigger.rgbButtons[2] & 0x80) {
				return true;
			}
			else {
				return false;
			}
		}

		//! キーボードの状態を読む。
		//! @detail 前回の状態を残してから読む。読めなかった時は、全キーを離した扱いにする。
		void GetKeyBuffer() {
			// キーボードを作れなかった環境では、全キーを離した扱いにする（マウスと同じ）。
			if (!m_dikeyboard) {
				memcpy(&m_oldkeybuffer, m_keybuffer, sizeof(m_keybuffer));
				memset(m_keybuffer, 0, sizeof(m_keybuffer));
				return;
			}
			HRESULT	hr;
			// デバイスの認識
			hr = m_dikeyboard->Acquire();
			// DirectInputから上書きする前に前回状態を保存し、低水準Trigger判定にも使えるようにする。
			memcpy(&m_oldkeybuffer, m_keybuffer, sizeof(m_keybuffer));
			hr = m_dikeyboard->GetDeviceState(sizeof(m_keybuffer), (LPVOID)&m_keybuffer);
			if (FAILED(hr)) {
				// フォーカス喪失などで読めない間は、前フレームの押下を残さず全キーを離した扱いにする。
				// 残すと、押したままフォーカスが外れたキーで操作が続いてしまう。
				memset(m_keybuffer, 0, sizeof(m_keybuffer));
				if (hr == DIERR_INPUTLOST || hr == DIERR_NOTACQUIRED) {
					// デバイスの認識
					hr = m_dikeyboard->Acquire();
				}
			}
		}

		//! キーが押されているかどうかをチェックする。
		//! @detail 取得方法：押されている間入力を取得
		//! @param [in] keyno チェックしたいキー番号
		//! @retval true  指定されたキーが押されている
		//! @retval false 押されていない
		bool CheckKeyBufferPress(int keyno) {
			if (m_keybuffer[keyno] & 0x80) {
				return true;
			}
			else {
				return false;
			}
		}

		//! キーが押された瞬間かどうかをチェックする（トリガー）。
		//! @detail 取得方法：押された瞬間だけ入力を取得
		//! @param [in] keyno チェックしたいキー番号
		//! @retval true  指定されたキーが、このフレームで押された
		//! @retval false 押されていない・前のフレームから押したまま
		bool CheckKeyBufferTrigger(int keyno) {
			if (((m_keybuffer[keyno] ^ m_oldkeybuffer[keyno]) & m_keybuffer[keyno]) & 0x80) {
				return true;
			}
			else {
				return false;
			}
		}

		//! DirectInputの終了処理。デバイスとDirectInput本体を解放する。
		//! @detail 何度呼んでもよい（解放した物はnullにする）。
		void Uninit() {
			// Deviceを先に解放し、最後にそれらを生成したDirectInput本体を解放する。
			// 解放した物はnullにして、Game::Uninitとデストラクタの両方から呼ばれても二重に解放しない。
			if (m_dikeyboard != nullptr) {
				m_dikeyboard->Unacquire();
				m_dikeyboard->Release();
				m_dikeyboard = nullptr;
			}
			if (m_dimouse != nullptr) {
				m_dimouse->Unacquire();
				m_dimouse->Release();
				m_dimouse = nullptr;
			}
			if (m_dinput != nullptr) {
				m_dinput->Release();
				m_dinput = nullptr;
			}
		}

		//! カーソル位置を画面中央にする。
		//! @detail 窓を前へ出してフォーカスを合わせてから、主な画面の真ん中へカーソルを置く。
		void SetCursorPosition() {

			int x = GetSystemMetrics(SM_CXSCREEN);
			int y = GetSystemMetrics(SM_CYSCREEN);
			SetForegroundWindow(m_hwnd);
			SetActiveWindow(m_hwnd);
			SetFocus(m_hwnd);
			SetCursorPos(x / 2, y / 2);
		}
	};
} // namespace Engine
