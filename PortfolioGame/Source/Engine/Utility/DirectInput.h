#pragma once
#define DIRECTINPUT_VERSION 0x0800	// Directinput8
#include	<dinput.h>

#pragma comment(lib,"dinput8.lib")
#pragma comment(lib,"dxguid.lib")	

namespace Engine {
	// DirectInput 8からKeyboard・Mouseの生状態を取得する低水準入力クラス。
	// ゲーム向けのTrigger・Release・保持時間への変換はInputManagerが担当する。
	class DirectInput {
	private:
		LPDIRECTINPUT8			m_dinput{};				// DirectInput8オブジェクト
		LPDIRECTINPUTDEVICE8	m_dikeyboard{};			// キーボードデバイス
		LPDIRECTINPUTDEVICE8	m_dimouse{};			// マウスデバイス
		char					m_keybuffer[256]{};		// 今回取得したキーボード状態。
		char					m_oldkeybuffer[256]{};	// 前回の入力キーボードバッファ
		DIMOUSESTATE2			m_MouseState{};			// マウスの状態
		DIMOUSESTATE2			m_MouseStateTrigger{};	// マウスの状態
		POINT					m_MousePoint{};			// マウス座標
		int						m_width{};				// マウスのＸ座標最大
		int						m_height{};				// マウスのＹ座標最大
		HWND					m_hwnd{};
		DirectInput() :m_dinput(nullptr), m_dikeyboard(nullptr), m_dimouse(nullptr) {}	// コンストラクタ
	public:
		// コピーコンストラクタと代入演算子を削除
		DirectInput(const DirectInput&) = delete;
		DirectInput& operator=(const DirectInput&) = delete;
		// ムーブコンストラクタとムーブ代入演算子を削除
		DirectInput(DirectInput&&) = delete;
		DirectInput& operator=(DirectInput&&) = delete;

		// シングルトンインスタンスを取得するための静的メソッド
		static DirectInput& Instance() {
			static DirectInput Instance;
			return Instance;
		}

		~DirectInput() {
			Uninit();
		}

		//----------------------------------
		// DirectInput 初期処理
		//
		//		P1 : インスタンス値
		//		P2 : ウインドウハンドル値
		//
		//	戻り値
		//		true : 初期化成功
		//		false : 初期化失敗
		//----------------------------------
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

		//----------------------------------
		// マウス状態取得処理
		//----------------------------------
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

		//----------------------------------
		// マウスＸ座標取得処理
		//----------------------------------
		int GetMousePosX() const {
			return m_MousePoint.x;
		}

		//----------------------------------
		// マウスＹ座標取得処理
		//----------------------------------
		int GetMousePosY() const {
			return m_MousePoint.y;
		}

		//----------------------------------
		// マウスの1フレーム相対移動量取得処理
		//----------------------------------
		LONG GetMouseDeltaX() const noexcept {
			return m_MouseState.lX;
		}

		LONG GetMouseDeltaY() const noexcept {
			return m_MouseState.lY;
		}

		// ホイールの1フレームの回転量（奥へ回すと正。1刻みは WHEEL_DELTA = 120）。
		LONG GetMouseWheelDelta() const noexcept {
			return m_MouseState.lZ;
		}

		// カーソル再配置に伴う移動量を捨て、次フレームへ持ち越さない。
		void ClearMouseDelta() noexcept {
			m_MouseState.lX = 0;
			m_MouseState.lY = 0;
			m_MouseState.lZ = 0;
		}

		//----------------------------------
		// マウス左ボタンチェック
		//----------------------------------
		bool GetMouseLButtonCheck() const {
			if (m_MouseState.rgbButtons[0] & 0x80) {
				return true;
			}
			else {
				return false;
			}
		}

		//----------------------------------
		// マウス右ボタンチェック
		//----------------------------------
		bool GetMouseRButtonCheck() const {
			if (m_MouseState.rgbButtons[1] & 0x80) {
				return true;
			}
			else {
				return false;
			}
		}

		//----------------------------------
		// マウス中央ボタンチェック
		//----------------------------------
		bool GetMouseCButtonCheck() const {
			if (m_MouseState.rgbButtons[2] & 0x80) {
				return true;
			}
			else {
				return false;
			}
		}

		//----------------------------------
		// マウス左ボタンチェック(トリガー)
		//----------------------------------
		bool GetMouseLButtonTrigger() const {
			if (m_MouseStateTrigger.rgbButtons[0] & 0x80) {
				return true;
			}
			else {
				return false;
			}
		}

		//----------------------------------
		// マウス右ボタンチェック(トリガー)
		//----------------------------------
		bool GetMouseRButtonTrigger() const {
			if (m_MouseStateTrigger.rgbButtons[1] & 0x80) {
				return true;
			}
			else {
				return false;
			}
		}

		//----------------------------------
		// マウス中央ボタンチェック(トリガー)
		//----------------------------------
		bool GetMouseCButtonTrigger() const {
			if (m_MouseStateTrigger.rgbButtons[2] & 0x80) {
				return true;
			}
			else {
				return false;
			}
		}

		//----------------------------------
		// キーボードバッファ取得処理
		//----------------------------------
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

		//----------------------------------
		// キーが押されているかどうかをチェックする
		//		p1 :　チェックしたいキー番号
		//	戻り値
		//		true : 指定されたキーが押されている
		// 取得方法：押されている間入力を取得
		//----------------------------------
		bool CheckKeyBufferPress(int keyno) {
			if (m_keybuffer[keyno] & 0x80) {
				return true;
			}
			else {
				return false;
			}
		}

		//----------------------------------
		// キーが押されているかどうかをチェックする
		//		p1 :　チェックしたいキー番号(トリガー)
		//	戻り値
		//		true : 指定されたキーが押されている
		// 取得方法：押された瞬間だけ入力を取得
		//----------------------------------
		bool CheckKeyBufferTrigger(int keyno) {
			if (((m_keybuffer[keyno] ^ m_oldkeybuffer[keyno]) & m_keybuffer[keyno]) & 0x80) {
				return true;
			}
			else {
				return false;
			}
		}

		//----------------------------------
		// DirectInput 終了処理
		//----------------------------------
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

		//----------------------------------
		// カーソル位置を画面中央にする
		//----------------------------------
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
