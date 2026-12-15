//! @file InputManager.cpp
//! @brief InputManagerの実装

#include "InputManager.h"

#include "../../Application/Application.h"
#include "../../Utility/ImGuiSystem/ImGuiSystem.h"

namespace Engine {
	namespace Manager {
		namespace {
			//----------------------------------------------------------------------------
			//! クライアント領域を、ClipCursorが要求する画面座標へ変換する。
			//! @param [in]  windowHandle 対象のウィンドウ
			//! @param [out] screenRect   クライアント領域（画面座標）
			//! @retval true  変換できて、幅と高さがある
			//! @retval false ウィンドウが無い・変換できない・幅か高さが無い
			//----------------------------------------------------------------------------
			bool TryGetClientScreenRect(HWND windowHandle, RECT& screenRect) noexcept
			{
				if (!windowHandle || !GetClientRect(windowHandle, &screenRect)) {
					return false;
				}

				POINT topLeft{ screenRect.left, screenRect.top };
				POINT bottomRight{ screenRect.right, screenRect.bottom };
				if (!ClientToScreen(windowHandle, &topLeft) ||
					!ClientToScreen(windowHandle, &bottomRight)) {
					return false;
				}

				screenRect = {
					topLeft.x,
					topLeft.y,
					bottomRight.x,
					bottomRight.y
				};
				return screenRect.left < screenRect.right &&
					screenRect.top < screenRect.bottom;
			}

			//----------------------------------------------------------------------------
			//! カーソルをクライアント中央へ戻す。
			//! @detail 非表示中も相対入力を取り続けられるようにする。
			//! @param [in] windowHandle 対象のウィンドウ
			//! @retval true  戻した
			//! @retval false クライアント領域を得られない・カーソルを動かせない
			//----------------------------------------------------------------------------
			bool RecenterCursor(HWND windowHandle) noexcept
			{
				RECT clientScreenRect{};
				if (!TryGetClientScreenRect(windowHandle, clientScreenRect)) {
					return false;
				}

				const int centerX =
					(clientScreenRect.left + clientScreenRect.right) / 2;
				const int centerY =
					(clientScreenRect.top + clientScreenRect.bottom) / 2;
				return SetCursorPos(centerX, centerY) != FALSE;
			}

			//----------------------------------------------------------------------------
			//! カーソルがクライアント領域の端に近いかを調べる。
			//! @detail 見えないカーソルがウィンドウの端へ近づいた時に、中央へ戻すかどうかを決める。
			//! @param [in] windowHandle 対象のウィンドウ
			//! @retval true  端に近い
			//! @retval false 端から離れている・位置を得られない
			//----------------------------------------------------------------------------
			bool IsCursorNearClientEdge(HWND windowHandle) noexcept
			{
				RECT clientScreenRect{};
				POINT cursorPosition{};
				if (!TryGetClientScreenRect(windowHandle, clientScreenRect) ||
					!GetCursorPos(&cursorPosition)) {
					return false;
				}

				constexpr LONG edgeMargin = 32;
				return cursorPosition.x <= clientScreenRect.left + edgeMargin ||
					cursorPosition.x >= clientScreenRect.right - edgeMargin ||
					cursorPosition.y <= clientScreenRect.top + edgeMargin ||
					cursorPosition.y >= clientScreenRect.bottom - edgeMargin;
			}

			//----------------------------------------------------------------------------
			//! カーソルの表示・非表示を切り替える。
			//! @detail ShowCursorは表示回数をカウンターで管理するため、目的の状態までそろえる。
			//! @param [in] visible trueで表示する
			//----------------------------------------------------------------------------
			void SetSystemCursorVisible(bool visible) noexcept
			{
				if (visible) {
					while (ShowCursor(TRUE) < 0) {
					}
					return;
				}

				while (ShowCursor(FALSE) >= 0) {
				}
			}
		}

		//----------------------------------------------------------------------------
		//! 1 つのキー情報を更新する。
		//! @detail 前回の状態を退避してから今の状態を入れ、押し始めた時刻と押している時間を記録する。
		//----------------------------------------------------------------------------
		void InputManager::UpdateKeyStates(
			KeyInfo& info,
			bool nowPressed,
			DWORD currentTime)
		{
			// wasPressedを更新前に退避することで、現在との2値からTriggerとReleaseを作れる。
			// 1フレーム前の状態を保存する。
			info.wasPressed = info.isPressed;

			if (nowPressed) {
				if (!info.isPressed) {
					// 押された瞬間。
					info.pressStartTime = currentTime;
					info.pressDuration = 0;
				}
				else {
					// 押され続けている間。
					info.pressDuration = currentTime - info.pressStartTime;
				}
				info.isPressed = true;
			}
			else {
				if (info.isPressed) {
					// 離された瞬間。
					info.lastHoldTime = currentTime - info.pressStartTime;
					info.pressDuration = 0;
				}
				info.isPressed = false;
			}
		}

		//----------------------------------------------------------------------------
		//! DirectInputをPollingし、KeyboardとMouse Buttonの前後状態を更新する。
		//! @detail 実際の入力を止めている間は、キー・ボタンを押していない扱いにし、マウスの移動量も捨てる。
		//----------------------------------------------------------------------------
		void InputManager::Update()
		{
			// この関数を1フレームに複数回呼ぶと瞬間入力が失われるため、Gameから1回だけ呼ぶ。
			const HWND windowHandle = Application::GetWindowHandle();
			if (m_isMouseLocked &&
				(!windowHandle || GetForegroundWindow() != windowHandle)) {
				// Alt+Tabなどでフォーカスを失ったら、OS操作を妨げないよう即座に解除する。
				SetMouseLocked(false);
			}
			// 固定中に窓が動いたり大きさが変わったりしても、固定する範囲を今のクライアント領域に合わせ直す。
			if (m_isMouseLocked && windowHandle) {
				RECT clientScreenRect{};
				if (TryGetClientScreenRect(windowHandle, clientScreenRect)) {
					RECT currentClip{};
					if (!GetClipCursor(&currentClip) || !EqualRect(&currentClip, &clientScreenRect)) {
						ClipCursor(&clientScreenRect);
					}
				}
			}

			DirectInput& directInput = DirectInput::Instance();

			// DirectInputからキーとマウスの現在状態を取得する。
			directInput.GetKeyBuffer();
			directInput.GetMouseState();

			// 実際の入力を止めている間は、マウスの移動量も捨てる（ボタンとキーは下で押していない扱いにする）。
			if (m_isDeviceInputBlocked) {
				directInput.ClearMouseDelta();
			}

			// マウスを捕まえた・放した直後の1フレームは、移動量を使わない。
			// 捕まえるクリックの前後の動きを、視点へ混ぜないため。
			if (m_ignoreNextMouseDelta) {
				directInput.ClearMouseDelta();
				m_ignoreNextMouseDelta = false;
			}

			if (m_isMouseLocked && windowHandle &&
				IsCursorNearClientEdge(windowHandle)) {
				// 見えないカーソルが窓の端へ寄ったら、中央へ戻す（端に張り付いたままにしない）。
				// この時、マウスの移動量は捨てない。
				// 移動量は、DirectInputが機器から直接読む相対値で、カーソルを置き直しても変わらない
				// （実測：一定の速さで動かし続けると、置き直したフレームも次のフレームも、ほかのフレームと同じ値だった）。
				// 以前は、この2フレームの移動量を捨てていた。
				// 視点を回し続けると、カーソルが端へ着くたびに視点が2フレーム止まり、
				// その分の回転も失われていた（回す速さによっては、1秒に何度も起きる）。
				RecenterCursor(windowHandle);
			}

			const DWORD now = GetTickCount();

			// キーボード256個分の状態を更新する。
			for (int index = 0; index < 256; ++index) {
				const bool pressed = !m_isDeviceInputBlocked &&
					directInput.CheckKeyBufferPress(index);
				UpdateKeyStates(m_keys[index], pressed, now);
			}

			// マウスの左右・中央ボタンを更新する。
			UpdateKeyStates(
				m_mouseButtons[LEFT],
				!m_isDeviceInputBlocked && directInput.GetMouseLButtonCheck(),
				now);
			UpdateKeyStates(
				m_mouseButtons[RIGHT],
				!m_isDeviceInputBlocked && directInput.GetMouseRButtonCheck(),
				now);
			UpdateKeyStates(
				m_mouseButtons[CENTER],
				!m_isDeviceInputBlocked && directInput.GetMouseCButtonCheck(),
				now);
		}

		//----------------------------------------------------------------------------
		//! キーが押されているかを返す。
		//----------------------------------------------------------------------------
		bool InputManager::IsKeyPressed(int keyCode) const
		{
			if (keyCode < 0 || keyCode >= 256) {
				return false;
			}
			return m_keys[keyCode].isPressed;
		}

		//----------------------------------------------------------------------------
		//! キーが押された瞬間かを返す。
		//----------------------------------------------------------------------------
		bool InputManager::IsKeyTriggered(int keyCode) const
		{
			if (keyCode < 0 || keyCode >= 256) {
				return false;
			}
			return m_keys[keyCode].isPressed &&
				!m_keys[keyCode].wasPressed;
		}

		//----------------------------------------------------------------------------
		//! キーが離された瞬間かを返す。
		//----------------------------------------------------------------------------
		bool InputManager::IsKeyReleased(int keyCode) const
		{
			if (keyCode < 0 || keyCode >= 256) {
				return false;
			}
			return !m_keys[keyCode].isPressed &&
				m_keys[keyCode].wasPressed;
		}

		//----------------------------------------------------------------------------
		//! キーが現在何ミリ秒押され続けているかを返す。
		//----------------------------------------------------------------------------
		DWORD InputManager::GetKeyHoldTime(int keyCode) const
		{
			if (keyCode < 0 || keyCode >= 256) {
				return 0;
			}
			return m_keys[keyCode].pressDuration;
		}

		//----------------------------------------------------------------------------
		//! キーが最後に離された時、何ミリ秒押されていたかを返す。
		//----------------------------------------------------------------------------
		DWORD InputManager::GetKeyLastHoldTime(int keyCode) const
		{
			if (keyCode < 0 || keyCode >= 256) {
				return 0;
			}
			return m_keys[keyCode].lastHoldTime;
		}

		//----------------------------------------------------------------------------
		//! キーボード・マウスの実際の入力を止めるかを設定する。
		//! @detail 自己検証やステージの検査の間に、手で触った入力が結果へ混ざらないようにするために使う。
		//----------------------------------------------------------------------------
		void InputManager::SetDeviceInputBlocked(bool blocked) noexcept
		{
			m_isDeviceInputBlocked = blocked;
			// 止めた時にマウスを取り込んでいたら放す（止めている間はクリックで取り込み直さない）。
			if (blocked) {
				SetMouseLocked(false);
			}
		}

		//----------------------------------------------------------------------------
		//! カーソルの表示とゲームWindow内への固定を切り替える。
		//! @detail 非Foreground時はロックせず、Focusを失った場合はUpdateで自動解除する。
		//! 固定している間は、ImGuiへのマウスの入力を止める。
		//----------------------------------------------------------------------------
		void InputManager::SetMouseLocked(bool locked) noexcept
		{
			if (locked == m_isMouseLocked) {
				return;
			}

			if (!locked) {
				// ClipCursorはプロセス終了時だけに頼らず、明示的に解除する。
				ClipCursor(nullptr);
				SetSystemCursorVisible(true);
				m_isMouseLocked = false;
				m_ignoreNextMouseDelta = true;
				ImGuiSystem::SetMouseInputEnabled(true);
				return;
			}

			const HWND windowHandle = Application::GetWindowHandle();
			if (!windowHandle || GetForegroundWindow() != windowHandle) {
				return;
			}

			// ClipCursorは画面座標を要求するため、Client領域を変換してから固定する。
			RECT clientScreenRect{};
			if (!TryGetClientScreenRect(windowHandle, clientScreenRect) ||
				!ClipCursor(&clientScreenRect)) {
				return;
			}

			SetSystemCursorVisible(false);
			m_isMouseLocked = true;
			m_ignoreNextMouseDelta = true;
			ImGuiSystem::SetMouseInputEnabled(false);
			RecenterCursor(windowHandle);
		}
	} // namespace Manager
} // namespace Engine
