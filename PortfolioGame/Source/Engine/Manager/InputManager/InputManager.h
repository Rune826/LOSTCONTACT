//! @file InputManager.h
//! @brief DirectInputの生データを1フレーム単位の押下状態へ変換するInputManager

#pragma once
#include <windows.h>
#include "../../Utility/DirectInput.h"

namespace Engine {
	namespace Manager {
		//! DirectInputの生データを1フレーム単位のPressed／Triggered／Releasedへ変換する。
		//! @detail Game::Updateの冒頭で1回更新し、以降の全Componentは同じ入力結果を参照する。
		class InputManager {
		public:
			//! マウスのボタン。
			enum MouseButton {
				LEFT,		//!< 左クリック
				RIGHT,		//!< 右クリック
				CENTER,		//!< 中央ボタン
			};
		private:
			//! 1つのキー（またはマウスボタン）の押下状態。
			//! @detail 現在と前回の組み合わせで押下・解放の瞬間を判定し、保持時間も記録する。
			struct KeyInfo {
				bool  isPressed = false;	//!< 現在押されているか
				bool  wasPressed = false;	//!< 1 フレーム前に押されていたか
				DWORD pressStartTime = 0;	//!< 押し始めた時刻 (ミリ秒)
				DWORD pressDuration = 0;	//!< 現在押され続けている時間 (ミリ秒)
				DWORD lastHoldTime = 0;		//!< 最後に離された時、何ミリ秒押されていたか
			};

			KeyInfo m_keys[256]{};		//!< キーボード256個分
			KeyInfo m_mouseButtons[8]{};	//!< マウスボタン8個分
			bool m_isMouseLocked = false;	//!< カーソルをゲーム画面内へ固定しているか
			bool m_ignoreNextMouseDelta = false;	//!< ロック切替やカーソル再配置直後の移動を捨てる
			bool m_isDeviceInputBlocked = false;	//!< キーボード・マウスの実際の入力を読まないか

			//! シングルトンなので、コンストラクターを非公開にする。
			InputManager() = default;

			//  1 つのキー情報を更新する。
			//! @param [in,out] info        更新するキー情報
			//! @param [in]     nowPressed  今押されているか
			//! @param [in]     currentTime 今の時刻（ミリ秒）
			void UpdateKeyStates(KeyInfo& info, bool nowPressed, DWORD currentTime);
		public:
			//! InputManagerのただ1つのインスタンスを返す。
			//! @return ただ1つのInputManager
			static InputManager& Instance() {
				static InputManager instance;
				return instance;
			}

			// コピー・ムーブ禁止
			InputManager(const InputManager&) = delete;
			InputManager& operator=(const InputManager&) = delete;
			InputManager(InputManager&&) = delete;
			InputManager& operator=(InputManager&&) = delete;

			//  DirectInputをPollingし、KeyboardとMouse Buttonの前後状態を更新する。
			void Update();

			//--------------------------------------------------------------
			//! @name キーボードの状態判定
			//! @detail keyCodeはDirectInputの `DIK_*` 定数。範囲外はfalseまたは0を返す。
			//--------------------------------------------------------------
			//!@{

			//  キーが押されているかを返す。
			//! @param [in] keyCode キー（`DIK_*`）
			//! @retval true  押されている
			//! @retval false 押されていない・範囲外
			bool IsKeyPressed(int keyCode) const;
			//  キーが押された瞬間かを返す。
			//! @param [in] keyCode キー（`DIK_*`）
			//! @retval true  このフレームで押された
			//! @retval false それ以外・範囲外
			bool IsKeyTriggered(int keyCode) const;
			//  キーが離された瞬間かを返す。
			//! @param [in] keyCode キー（`DIK_*`）
			//! @retval true  このフレームで離された
			//! @retval false それ以外・範囲外
			bool IsKeyReleased(int keyCode) const;

			//  キーが現在何ミリ秒押され続けているかを返す。
			//! @param [in] keyCode キー（`DIK_*`）
			//! @return 押され続けている時間（ミリ秒）。押されていない・範囲外なら0
			DWORD GetKeyHoldTime(int keyCode) const;
			//  キーが最後に離された時、何ミリ秒押されていたかを返す。
			//! @param [in] keyCode キー（`DIK_*`）
			//! @return 最後に押されていた時間（ミリ秒）。範囲外なら0
			DWORD GetKeyLastHoldTime(int keyCode) const;

			//!@}

			//--------------------------------------------------------------
			//! @name マウスの状態判定
			//--------------------------------------------------------------
			//!@{

			//! マウスボタンが押されているかを返す。
			//! @param [in] btn ボタン
			//! @retval true  押されている
			//! @retval false 押されていない
			bool  IsMousePressed(MouseButton btn) const { return  m_mouseButtons[btn].isPressed && true; }
			//! マウスボタンが押された瞬間かを返す。
			//! @param [in] btn ボタン
			//! @retval true  このフレームで押された
			//! @retval false それ以外
			bool  IsMouseTriggered(MouseButton btn) const { return  m_mouseButtons[btn].isPressed && !m_mouseButtons[btn].wasPressed; }
			//! マウスボタンが離された瞬間かを返す。
			//! @param [in] btn ボタン
			//! @retval true  このフレームで離された
			//! @retval false それ以外
			bool  IsMouseReleased(MouseButton btn) const { return !m_mouseButtons[btn].isPressed && m_mouseButtons[btn].wasPressed; }
			//! マウスボタンが現在何ミリ秒押され続けているかを返す。
			//! @param [in] btn ボタン
			//! @return 押され続けている時間（ミリ秒）。押されていなければ0
			DWORD GetMouseHoldTime(MouseButton btn) const { return m_mouseButtons[btn].pressDuration; }
			//! マウスボタンが最後に離された時、何ミリ秒押されていたかを返す。
			//! @param [in] btn ボタン
			//! @return 最後に押されていた時間（ミリ秒）
			DWORD GetMouseLastHoldTime(MouseButton btn) const { return m_mouseButtons[btn].lastHoldTime; }

			//!@}

			//--------------------------------------------------------------
			//! @name マウスの座標と移動量
			//--------------------------------------------------------------
			//!@{

			//! マウスのX座標を返す。
			//! @return マウスのX座標（DirectInputの値）
			int GetMouseX() const { return DirectInput::Instance().GetMousePosX(); }
			//! マウスのY座標を返す。
			//! @return マウスのY座標（DirectInputの値）
			int GetMouseY() const { return DirectInput::Instance().GetMousePosY(); }

			//! マウスが1フレームで横へ移動した相対量を返す。
			//! @return 横の移動量
			int GetMouseDeltaX() const noexcept {
				return static_cast<int>(DirectInput::Instance().GetMouseDeltaX());
			}
			//! マウスが1フレームで縦へ移動した相対量を返す。
			//! @return 縦の移動量
			int GetMouseDeltaY() const noexcept {
				return static_cast<int>(DirectInput::Instance().GetMouseDeltaY());
			}
			//! ホイールを1フレームで回した量を返す。
			//! @return 回した量（奥へ回すと正。1刻みは120）
			int GetMouseWheel() const noexcept {
				return static_cast<int>(DirectInput::Instance().GetMouseWheelDelta());
			}

			//!@}

			//  カーソルの表示とゲームWindow内への固定を切り替える。
			//! @param [in] locked trueで隠して固定する。非Foreground時はロックしない
			void SetMouseLocked(bool locked) noexcept;
			//! カーソルをゲーム画面内へ固定しているかを返す。
			//! @retval true  固定している
			//! @retval false 固定していない
			bool IsMouseLocked() const noexcept { return m_isMouseLocked; }

			//  キーボード・マウスの実際の入力を止めるかを設定する。
			//! @param [in] blocked trueの間は、実際の入力を「何も押していない・動かしていない」として扱う
			void SetDeviceInputBlocked(bool blocked) noexcept;
			//! キーボード・マウスの実際の入力を止めているかを返す。
			//! @retval true  止めている
			//! @retval false 読んでいる
			bool IsDeviceInputBlocked() const noexcept { return m_isDeviceInputBlocked; }
		};
	} // namespace Manager
} // namespace Engine

