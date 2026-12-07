#pragma once
#include <windows.h>
#include "../../Utility/DirectInput.h"

namespace Engine {
	namespace Manager {
		// DirectInputの生データを1フレーム単位のPressed／Triggered／Releasedへ変換する。
		// Game::Updateの冒頭で1回更新し、以降の全Componentは同じ入力結果を参照する。
		class InputManager {
		public:
			enum MouseButton {
				LEFT,		// 左クリック
				RIGHT,		// 右クリック
				CENTER,		// 中央ボタン
			};
		private:
			struct KeyInfo {
				// 現在と前回の組み合わせで押下・解放の瞬間を判定し、保持時間も記録する。
				bool  isPressed = false;	// 現在押されているか
				bool  wasPressed = false;	// 1 フレーム前に押されていたか
				DWORD pressStartTime = 0;	// 押し始めた時刻 (ミリ秒)
				DWORD pressDuration = 0;	// 現在押され続けている時間 (ミリ秒)
				DWORD lastHoldTime = 0;		// 最後に離された時、何ミリ秒押されていたか
			};

			KeyInfo m_keys[256]{};		// キーボード256個分
			KeyInfo m_mouseButtons[8]{};	// マウスボタン8個分
			bool m_isMouseLocked = false;	// カーソルをゲーム画面内へ固定しているか
			bool m_ignoreNextMouseDelta = false;	// ロック切替やカーソル再配置直後の移動を捨てる
			bool m_isDeviceInputBlocked = false;	// キーボード・マウスの実際の入力を読まないか

			// シングルトンなのでprivate化
			InputManager() = default;

			// 1 つのキー情報を更新する内部処理
			void UpdateKeyStates(KeyInfo& info, bool nowPressed, DWORD currentTime);
		public:
			// InputManagerのインスタンスを取得するための静的メソッド
			static InputManager& Instance() {
				static InputManager instance;
				return instance;
			}

			// コピー・ムーブ禁止
			InputManager(const InputManager&) = delete;
			InputManager& operator=(const InputManager&) = delete;
			InputManager(InputManager&&) = delete;
			InputManager& operator=(InputManager&&) = delete;

			// DirectInputをPollingし、KeyboardとMouse Buttonの前後状態を更新する。
			void Update();

			// -------------------------
			// キーボードの状態判定関数
			//--------------------------
			// keyCodeはDirectInputのDIK_*定数。範囲外はfalseまたは0を返す。
			bool IsKeyPressed(int keyCode) const;	// キーが押されているか
			bool IsKeyTriggered(int keyCode) const;	// キーが押された瞬間
			bool IsKeyReleased(int keyCode) const;	// キーが離された瞬間

			DWORD GetKeyHoldTime(int keyCode) const;	// 現在何ミリ秒押され続けているか
			DWORD GetKeyLastHoldTime(int keyCode) const;	// 最後に離された時、何ミリ秒押されていたか

			// -------------------------
			// マウスの状態判定関数
			//--------------------------
			bool  IsMousePressed(MouseButton btn) const { return  m_mouseButtons[btn].isPressed && true; }								// マウスボタンが押されているか
			bool  IsMouseTriggered(MouseButton btn) const { return  m_mouseButtons[btn].isPressed && !m_mouseButtons[btn].wasPressed; }	// マウスボタンが押された瞬間
			bool  IsMouseReleased(MouseButton btn) const { return !m_mouseButtons[btn].isPressed && m_mouseButtons[btn].wasPressed; }	// マウスボタンが離された瞬間
			DWORD GetMouseHoldTime(MouseButton btn) const { return m_mouseButtons[btn].pressDuration; }									// 現在何ミリ秒押され続けているか
			DWORD GetMouseLastHoldTime(MouseButton btn) const { return m_mouseButtons[btn].lastHoldTime; }								// 最後に離された時、何ミリ秒押されていたか

			// -------------------------	
			// マウスの座標取得関数
			//--------------------------
			int GetMouseX() const { return DirectInput::Instance().GetMousePosX(); }	// マウスのX座標を取得
			int GetMouseY() const { return DirectInput::Instance().GetMousePosY(); }	// マウスのY座標を取得

			// マウスが1フレームで移動した相対量を取得する。
			int GetMouseDeltaX() const noexcept {
				return static_cast<int>(DirectInput::Instance().GetMouseDeltaX());
			}
			int GetMouseDeltaY() const noexcept {
				return static_cast<int>(DirectInput::Instance().GetMouseDeltaY());
			}
			// ホイールを1フレームで回した量（奥へ回すと正。1刻みは120）。
			int GetMouseWheel() const noexcept {
				return static_cast<int>(DirectInput::Instance().GetMouseWheelDelta());
			}

			// カーソルの表示とゲームWindow内への固定を切り替える。
			// 非Foreground時はロックせず、Focusを失った場合はUpdateで自動解除する。
			void SetMouseLocked(bool locked) noexcept;
			bool IsMouseLocked() const noexcept { return m_isMouseLocked; }

			// trueの間は、キーボード・マウスの実際の入力を「何も押していない・動かしていない」として扱う。
			// 自己検証やステージの検査の間に、手で触った入力が結果へ混ざらないようにするために使う。
			void SetDeviceInputBlocked(bool blocked) noexcept;
			bool IsDeviceInputBlocked() const noexcept { return m_isDeviceInputBlocked; }
		};
	} // namespace Manager
} // namespace Engine

