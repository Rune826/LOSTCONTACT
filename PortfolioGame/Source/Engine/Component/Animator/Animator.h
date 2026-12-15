//! @file Animator.h
//! @brief アニメーションクリップから骨の姿勢を作り、SkinnedModelRendererへ渡すAnimatorコンポーネント

#pragma once

#include <memory>
#include <string>
#include <vector>

#include "../Component.h"
#include "../../Utility/CommonTypes.h"

namespace Engine {
	namespace Resource {
		class AnimationClipResource;
		class SkinnedModelResource;
	}

	namespace Component {
		class SkinnedModelRenderer;

		//! 同じGameObjectのSkinnedModelRendererへ、アニメーションクリップから作った姿勢を毎フレーム渡すコンポーネント。
		//! @detail クリップの切り替えは慣性補間で行う。切り替えた後は新しいクリップだけを再生し、
		//! 切り替える直前の姿勢との差（骨ごとの位置・回転・拡大率）を、直前に姿勢が動いていた速さを引き継いで、
		//! 指定の秒数でちょうど0になるよう滑らかに縮める（古いクリップは再生し続けない）。
		//!
		//! レイヤーを足すと、指定した骨から先だけを別のクリップで上書きできる（歩きながら上半身だけ構える、など）。
		//!
		//! 位置は動かさない（Transformはゲーム側が動かす）。押し戻し後の状態で決めた動きを映すためLateUpdateで動く。
		//! どのクリップを再生するかをLateUpdateで決めるComponentは、このComponentより先に追加すれば同じフレームに反映される。
		//! 後に追加すると切り替えが1フレーム遅れるが、そのフレームの骨の行列（GetBoneModelMatrix）を読める
		//! （手に物を持たせるComponentは、ずれないよう後に追加する）。
		class Animator : public Component {
		public:
			//! Playでクリップを再生する時の指定。
			struct PlayOptions {
				//! 切り替える直前の姿勢との差を、慣性補間で0まで縮める秒数。0なら即座に切り替える。
				float FadeSeconds = 0.1f;
				//! 最後まで行ったら頭へ戻って繰り返すか。falseなら最後の姿勢で止まる。
				bool Loop = true;
				//! 再生の速さ（1で元の速さ）。
				float Speed = 1.0f;
				//! 前のクリップと同じ割合の位置（0〜1）から始める。歩き→走りの切り替えで、出ている足の左右を合わせる。
				bool KeepPhase = false;
				//! 同じクリップを再生中でも、頭からやり直す。
				bool Restart = false;
			};

			Animator() = default;

			void Init() override;
			void LateUpdate(float deltaTime) override;
			void Uninit() override;

			//  レイヤーを足して番号を返す（最初からあるレイヤー0は全身）。
			//! @param [in] maskRootBone         このレイヤーが上書きし始める骨の名前。この骨から先の骨だけを上書きする
			//! @param [in] keepModelOrientation trueなら、maskRootBoneの向きを「このレイヤーのクリップを単独で再生した時の、
			//! モデルの座標での向き」に合わせる（親から見た角度をそのまま写さない）
			//! @return 足したレイヤーの番号。骨が見つからない・モデルが無い時は-1
			int AddLayer(const std::string& maskRootBone, bool keepModelOrientation = false);
			//  レイヤーが下のレイヤーを上書きする強さ（0〜1）を設定する。レイヤー0は常に1。
			//! @param [in] layer  レイヤーの番号。0・範囲外なら何もしない
			//! @param [in] weight 上書きする強さ。0〜1に収める。有限でなければ何もしない
			void SetLayerWeight(int layer, float weight) noexcept;
			//  レイヤーが下のレイヤーを上書きする強さを返す。
			//! @param [in] layer レイヤーの番号
			//! @return 上書きする強さ（0〜1）。範囲外の番号なら0
			float GetLayerWeight(int layer) const noexcept;

			//  クリップを再生する。同じクリップを再生中なら、速さと繰り返しだけを更新して続ける（Restartを除く）。
			//! @param [in] clip       再生するクリップ。nullptr・未読み込みのクリップは無視する
			//! @param [in] options    切り替えの秒数・繰り返し・速さなどの指定
			//! @param [in] layerIndex 再生するレイヤーの番号
			void Play(
				std::shared_ptr<Resource::AnimationClipResource> clip,
				const PlayOptions& options = {},
				int layer = 0);
			//  レイヤーの再生の速さを変える。
			//! @param [in] speed 再生の速さ（1で元の速さ）。有限でなければ何もしない
			//! @param [in] layer レイヤーの番号
			void SetSpeed(float speed, int layer = 0) noexcept;
			//  再生位置を秒で決める。
			//! @param [in] seconds 再生位置（秒）。繰り返すクリップは0〜長さへ折り返し、繰り返さないクリップは0〜長さに収める
			//! @param [in] layer   レイヤーの番号
			void SetTime(float seconds, int layer = 0) noexcept;

			//  レイヤーが再生しているクリップを返す。
			//! @param [in] layer レイヤーの番号
			//! @return 再生しているクリップ。無い・範囲外の番号なら空
			const std::shared_ptr<Resource::AnimationClipResource>& GetClip(int layer = 0) const noexcept;
			//  再生位置の割合を返す。
			//! @param [in] layer レイヤーの番号
			//! @return 再生位置の割合（0〜1）。クリップが無ければ0
			float GetNormalizedTime(int layer = 0) const noexcept;
			//  繰り返さないクリップが最後まで再生されたかを返す。
			//! @param [in] layer レイヤーの番号
			//! @retval true  最後まで再生された
			//! @retval false まだ途中か、繰り返すクリップ。範囲外の番号も
			bool IsFinished(int layer = 0) const noexcept;

			//  骨の番号を名前で探す。
			//! @param [in] name 骨の名前
			//! @return 骨の番号。無ければ-1
			int FindBone(const std::string& name) const noexcept;
			//  直前に作った姿勢での、骨の行列を返す。
			//! @param [in] bone 骨の番号
			//! @return 骨の行列（モデルの座標。SkinnedModelRendererのModelOffsetとTransformを掛ける前）。番号が範囲外なら単位行列
			const Matrix4x4& GetBoneModelMatrix(int bone) const noexcept;

			//  腕や脚（つながった2本の骨）を曲げて、その先の骨（手や足）の原点を、モデルの座標のtargetへ届かせる（2ボーンIK）。
			//! @param [in] upperBone  根の側の骨（上腕）
			//! @param [in] middleBone 中の骨（前腕）。upperBoneの子である事
			//! @param [in] endBone    先の骨（手）。middleBoneの子である事
			//! @param [in] target     届かせる先（モデルの座標）
			//! @param [in] weight     効かせる度合い（0〜1）。0なら何もしない。途中の値は、今の位置とtargetの間へ届かせる
			void ReachWithLimb(int upperBone, int middleBone, int endBone, const Vector3& target, float weight);

			//  boneと、その先の全部の骨を、boneの位置を通るモデルの上向き（+Y）の軸まわりにradiansだけ回す（ねじる）。
			//! @param [in] bone    回し始める骨の番号
			//! @param [in] radians 回す角度（ラジアン）。向きはTransformのヨーと同じ（ワールドで+Zから+Xへ回すと正）
			void RotateBoneAroundUp(int bone, float radians);
			//  boneと、その先の全部の骨を、boneの位置を通るaxisの軸まわりにradiansだけ回す。
			//! @param [in] bone    回し始める骨の番号
			//! @param [in] axis    回す軸（モデルの座標の向き。長さ1）
			//! @param [in] radians 回す角度（ラジアン）。回る向きはMatrix4x4::CreateFromAxisAngleと同じ
			void RotateBoneAroundAxis(int bone, const Vector3& axis, float radians);

			//  時間を進めずに、今の状態で姿勢を作り直してSkinnedModelRendererへ渡す。
			void Evaluate();

			//--------------------------------------------------------------
			//! @name シーンエディタの「モーション」の窓が使う物
			//--------------------------------------------------------------
			//!@{

			//! 骨で動かすモデルを返す。
			//! @return SkinnedModelRendererから受け取ったモデル。Initの前は空
			const std::shared_ptr<Resource::SkinnedModelResource>& GetModel() const noexcept { return m_model; }
			//! レイヤーの数を返す。
			//! @return レイヤーの数（レイヤー0を含む）
			int GetLayerCount() const noexcept { return static_cast<int>(m_layers.size()); }
			//! レイヤーの再生位置を返す。
			//! @param [in] layer レイヤーの番号
			//! @return 再生位置（秒）。範囲外の番号なら0
			float GetTime(int layer = 0) const noexcept { return IsValidLayer(layer) ? m_layers[layer].Time : 0.0f; }
			//! レイヤーの再生の速さを返す。
			//! @param [in] layer レイヤーの番号
			//! @return 再生の速さ。範囲外の番号なら0
			float GetSpeed(int layer = 0) const noexcept { return IsValidLayer(layer) ? m_layers[layer].Speed : 0.0f; }

			//  確かめ用の再生を始める。このクリップだけで全身の姿勢を作る。
			//! @param [in] clip 確かめるクリップ。nullptr・未読み込みのクリップは無視する
			void BeginPreview(std::shared_ptr<Resource::AnimationClipResource> clip);
			//  確かめ用の再生を終え、元のレイヤーの姿勢へ戻す。
			void EndPreview();
			//! 確かめ用の再生中かを返す。
			//! @retval true  確かめ用の再生中
			//! @retval false 元のレイヤーで姿勢を作っている
			bool IsPreviewing() const noexcept { return m_isPreviewing; }
			//! 確かめ用に再生しているクリップを返す。
			//! @return 確かめ用のクリップ。確かめていなければ空
			const std::shared_ptr<Resource::AnimationClipResource>& GetPreviewClip() const noexcept { return m_preview.Clip; }
			//! 確かめ用の再生位置を返す。
			//! @return 確かめ用の再生位置（秒）
			float GetPreviewTime() const noexcept { return m_preview.Time; }
			//  確かめ用の再生位置を秒で決める（移っている途中なら、移り終えた姿勢にする）。
			//! @param [in] seconds 再生位置（秒）。0〜長さに収める
			void SetPreviewTime(float seconds);
			//  確かめ用の再生をdeltaTime秒だけ進める。
			//! @param [in] deltaTime 進める秒数
			//! @param [in] loop      最後まで行ったら頭へ戻るか。falseなら最後の姿勢で止まる
			void AdvancePreview(float deltaTime, bool loop);
			//  確かめ用の再生を始める時に移る秒数を設定する。
			//! @param [in] seconds 移る秒数。どのモーションを再生するか決めるComponentが、自分の切り替えの秒数を渡しておく。負は0にする
			void SetPreviewFadeSeconds(float seconds) noexcept;

			//!@}

		private:
			//! 骨ごとの、親から見た位置・回転・拡大率。
			struct LocalPose {
				std::vector<Vector3> Translations;		//!< 骨ごとの位置
				std::vector<Quaternion> Rotations;		//!< 骨ごとの回転
				std::vector<Vector3> Scales;			//!< 骨ごとの拡大率
			};

			//! 慣性補間の1本ぶんの差の縮み方。
			//! @detail 始めの差（正）と、その差が変わっていた速さから、終わる時に差・速さ・加速度が0になる5次式を作る。
			//! 差は X0 + V0 t + (A0 / 2) t² + C t³ + B t⁴ + A t⁵ で表す。
			struct InertialCurve {
				float X0 = 0.0f;		//!< 始めの差
				float V0 = 0.0f;		//!< 始めの、差が変わる速さ
				float A0 = 0.0f;		//!< 始めの、差が変わる加速度
				float A = 0.0f;			//!< 5次の係数
				float B = 0.0f;			//!< 4次の係数
				float C = 0.0f;			//!< 3次の係数
				float Duration = 0.0f;	//!< 差が0になるまでの秒数（0なら差は無い）
				//  始めの差と速さから、差の縮み方を決める。
				//! @param [in] x0           始めの差（正）。小さすぎる・有限でない時は、差は無い扱い
				//! @param [in] v0           始めの、差が変わっていた速さ
				//! @param [in] blendSeconds 差を0まで縮める秒数
				void Set(float x0, float v0, float blendSeconds) noexcept;
				//  切り替えてからtime秒の時の差を返す。
				//! @param [in] time 切り替えてからの秒数
				//! @return その時の差。Durationを過ぎていれば0
				float Evaluate(float time) const noexcept;
			};
			//! 骨ごとの、切り替えた時の差。位置と拡大率は差の向き、回転は差の回転軸に沿って縮める。
			struct InertialBone {
				Vector3 TranslationAxis = Vector3::Zero;	//!< 位置の差の向き（長さ1）
				Vector3 RotationAxis = Vector3::Zero;		//!< 回転の差の回転軸（長さ1）
				Vector3 ScaleAxis = Vector3::Zero;			//!< 拡大率の差の向き（長さ1）
				InertialCurve Translation;					//!< 位置の差の縮み方
				InertialCurve Rotation;						//!< 回転の差（角度）の縮み方
				InertialCurve Scale;						//!< 拡大率の差の縮み方
			};

			//! 1つのレイヤーの、再生中のクリップと姿勢・切り替えの状態。
			struct Layer {
				std::shared_ptr<Resource::AnimationClipResource> Clip;	//!< 再生しているクリップ
				std::vector<int> TrackBones;	//!< クリップのトラックごとの、動かす骨の番号（骨が無ければ-1）
				std::vector<float> Mask;		//!< 骨ごとの、このレイヤーが効く度合い（0か1）
				int RootBone = -1;				//!< このレイヤーが上書きし始める骨（レイヤー0は-1）
				bool KeepsModelOrientation = false;	//!< RootBoneの向きを、モデルの座標での向きで合わせるか
				//! 直前に作った、このレイヤーの姿勢（慣性補間の差を足した後。画面に出ている姿勢）。
				LocalPose Pose;
				//! その1フレーム前の姿勢（切り替えた時に、姿勢が動いていた速さを求める）。
				LocalPose PreviousPose;
				float PreviousDeltaTime = 0.0f;	//!< PreviousPoseからPoseまでの秒数
				//! 切り替えた後、まだ差を求めていない（次に姿勢を作る時に、新しいクリップの姿勢と比べて求める）。
				//! @detail 切り替えた直後にSetTimeで再生位置を決め直しても、決め直した位置の姿勢と比べられる。
				bool HasPendingTransition = false;
				LocalPose TransitionFrom;		//!< 切り替える直前の姿勢
				LocalPose TransitionFromPrevious;	//!< その1フレーム前の姿勢
				float TransitionDeltaTime = 0.0f;	//!< その2つの間の秒数（0なら、止まっていたとみなす）
				std::vector<InertialBone> Inertial;	//!< 骨ごとの、縮めている途中の差
				float FadeSeconds = 0.0f;		//!< 差を0まで縮める秒数
				float FadeElapsed = 0.0f;		//!< 切り替えてからの秒数
				float Time = 0.0f;				//!< 再生位置（秒）
				float Speed = 1.0f;				//!< 再生の速さ（1で元の速さ）
				float Weight = 1.0f;			//!< 下のレイヤーを上書きする強さ（0〜1）
				bool Loop = true;				//!< 最後まで行ったら頭へ戻って繰り返すか
				bool HasPose = false;			//!< Poseを作ってあるか
				bool HasPreviousPose = false;	//!< PreviousPoseがあるか
				bool IsFinished = false;		//!< 繰り返さないクリップが最後まで再生されたか
			};

			//! レイヤーの番号が範囲内かを返す。
			//! @param [in] layer レイヤーの番号
			//! @retval true  範囲内
			//! @retval false 範囲外
			bool IsValidLayer(int layer) const noexcept {
				return layer >= 0 && static_cast<std::size_t>(layer) < m_layers.size();
			}
			//  姿勢を骨の数にそろえ、バインド姿勢で埋める。
			//! @param [out] pose そろえる姿勢
			void ResizePose(LocalPose& pose) const;
			//  レイヤーの今の再生位置で姿勢を作り、切り替えの途中なら差を足す。
			//! @param [in,out] layer 姿勢を作るレイヤー
			void EvaluateLayer(Layer& layer);
			//  切り替えを始める。
			//! @param [in,out] layer        切り替えるレイヤー
			//! @param [in]     from         切り替える直前の姿勢
			//! @param [in]     fromPrevious fromの1フレーム前の姿勢
			//! @param [in]     deltaTime    fromPreviousからfromまでの秒数。0以下なら、止まっていたとみなす
			//! @param [in]     blendSeconds 差を0まで縮める秒数
			static void BeginTransition(Layer& layer, const LocalPose& from, const LocalPose& fromPrevious, float deltaTime, float blendSeconds);
			//  新しいクリップの姿勢（layer.Pose）と、切り替える直前の姿勢から、骨ごとの差と縮み方を求める。
			//! @param [in,out] layer 差を求めるレイヤー
			static void ComputeInertialOffsets(Layer& layer);
			//  layer.Poseに、縮めている途中の差を足す。
			//! @param [in,out] layer 差を足すレイヤー
			static void ApplyInertialOffsets(Layer& layer);
			//  レイヤーの姿勢でのboneの「モデルの座標での向き」を、今の最終姿勢（boneより根の側）の上で再現する、親から見た回転を返す。
			//! @param [in] layer 向きの元にするレイヤー
			//! @param [in] bone  骨の番号
			//! @return 親から見た回転
			Quaternion MakeRotationKeepingModelOrientation(const Layer& layer, int bone) const;
			//  rootBoneと、その先の全部の骨（子・孫…）を、モデルの座標の点pivotを中心にrotationだけ回す。
			//! @param [in] rootBone 回し始める骨の番号
			//! @param [in] pivot    回す中心（モデルの座標）
			//! @param [in] rotation 回転の行列
			void RotateSubtree(int rootBone, const Vector3& pivot, const Matrix4x4& rotation);
			//  クリップのトラックを、名前でこのモデルの骨へ対応させる。
			//! @param [in,out] layer 対応を入れるレイヤー
			//! @param [in]     clip  対応させるクリップ
			void BindTracks(Layer& layer, const Resource::AnimationClipResource& clip) const;

			SkinnedModelRenderer* m_renderer = nullptr;	//!< 姿勢を渡す相手。同じGameObjectが所有する非所有参照。
			std::shared_ptr<Resource::SkinnedModelResource> m_model;	//!< 骨で動かすモデル（SkinnedModelRendererと共有）
			std::vector<Layer> m_layers;				//!< レイヤー。0番は全身
			//! 確かめ用の再生（エディタ）。確かめている間は、このレイヤーだけで姿勢を作る。
			Layer m_preview;
			bool m_isPreviewing = false;				//!< 確かめ用の再生中か
			float m_previewFadeSeconds = 0.1f;			//!< 確かめ用の再生を始める時に移る秒数
			LocalPose m_finalPose;						//!< レイヤーを重ねた最終姿勢
			std::vector<Matrix4x4> m_modelMatrices;	//!< 骨ごとの、モデルの座標での行列
			std::vector<Matrix4x4> m_skinMatrices;	//!< 骨ごとの、Offset × モデルの座標での行列
		};
	} // namespace Component
} // namespace Engine
