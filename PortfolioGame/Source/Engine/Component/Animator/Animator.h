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

		// 同じGameObjectのSkinnedModelRendererへ、アニメーションクリップから作った姿勢を毎フレーム渡すコンポーネント。
		//  - クリップの切り替えは慣性補間で行う。切り替えた後は新しいクリップだけを再生し、切り替える直前の姿勢との差（骨ごとの位置・回転・拡大率）を、
		//    直前に姿勢が動いていた速さを引き継いで、指定の秒数でちょうど0になるよう滑らかに縮める（古いクリップは再生し続けない）。
		//  - レイヤーを足すと、指定した骨から先だけを別のクリップで上書きできる（歩きながら上半身だけ構える、など）。
		// 位置は動かさない（Transformはゲーム側が動かす）。押し戻し後の状態で決めた動きを映すためLateUpdateで動く。
		// どのクリップを再生するかをLateUpdateで決めるComponentは、このComponentより先に追加すれば同じフレームに反映される。
		// 後に追加すると切り替えが1フレーム遅れるが、そのフレームの骨の行列（GetBoneModelMatrix）を読める
		// （手に物を持たせるComponentは、ずれないよう後に追加する）。
		class Animator : public Component {
		public:
			struct PlayOptions {
				// 切り替える直前の姿勢との差を、慣性補間で0まで縮める秒数。0なら即座に切り替える。
				float FadeSeconds = 0.1f;
				// 最後まで行ったら頭へ戻って繰り返すか。falseなら最後の姿勢で止まる。
				bool Loop = true;
				// 再生の速さ（1で元の速さ）。
				float Speed = 1.0f;
				// 前のクリップと同じ割合の位置（0〜1）から始める。歩き→走りの切り替えで、出ている足の左右を合わせる。
				bool KeepPhase = false;
				// 同じクリップを再生中でも、頭からやり直す。
				bool Restart = false;
			};

			Animator() = default;

			void Init() override;
			void LateUpdate(float deltaTime) override;
			void Uninit() override;

			// レイヤーを足して番号を返す（最初からあるレイヤー0は全身）。maskRootBoneから先の骨だけを、このレイヤーが上書きする。
			// 骨が見つからなければ-1。足した直後の重みは0（SetLayerWeightで上げる）。
			// keepModelOrientationがtrueなら、maskRootBoneの向きを「このレイヤーのクリップを単独で再生した時の、モデルの座標での向き」に合わせる
			// （親から見た角度をそのまま写さない）。下のレイヤーで腰が傾いても、上半身はクリップどおりの向きを保つ
			// （しゃがんだ脚の上に、立って構えた上半身をまっすぐ載せる、など）。
			int AddLayer(const std::string& maskRootBone, bool keepModelOrientation = false);
			// レイヤーが下のレイヤーを上書きする強さ（0〜1）。レイヤー0は常に1。
			void SetLayerWeight(int layer, float weight) noexcept;
			float GetLayerWeight(int layer) const noexcept;

			// クリップを再生する。同じクリップを再生中なら、速さと繰り返しだけを更新して続ける（Restartを除く）。
			// nullptr・未読み込みのクリップは無視する。
			void Play(
				std::shared_ptr<Resource::AnimationClipResource> clip,
				const PlayOptions& options = {},
				int layer = 0);
			void SetSpeed(float speed, int layer = 0) noexcept;
			// 再生位置を秒で決める（繰り返すクリップは0〜長さへ折り返し、繰り返さないクリップは0〜長さに収める）。
			// 別のレイヤーの再生位置に合わせる時に使う（しゃがみ歩きの脚に、歩きの腕の振りを合わせる、など）。
			void SetTime(float seconds, int layer = 0) noexcept;

			const std::shared_ptr<Resource::AnimationClipResource>& GetClip(int layer = 0) const noexcept;
			// 再生位置の割合（0〜1）。クリップが無ければ0。
			float GetNormalizedTime(int layer = 0) const noexcept;
			// 繰り返さないクリップが最後まで再生されたか。
			bool IsFinished(int layer = 0) const noexcept;

			// 骨の番号（無ければ-1）と、直前に作った姿勢でのその骨の行列（モデルの座標。SkinnedModelRendererの
			// ModelOffsetとTransformを掛ける前）。手に物を持たせる・頭の高さを測る時に使う。番号が範囲外なら単位行列。
			int FindBone(const std::string& name) const noexcept;
			const Matrix4x4& GetBoneModelMatrix(int bone) const noexcept;

			// 腕や脚（つながった2本の骨）を曲げて、その先の骨（手や足）の原点を、モデルの座標のtargetへ届かせる（2ボーンIK）。
			// upperBone → middleBone → endBone は、親子で直接つながっている事（上腕 → 前腕 → 手）。
			//  - 肘（middleBone）の曲げる向きは、今の姿勢の曲がり方を保つ。届かない距離なら、伸ばし切った所で止まる。
			//  - 先の骨（手）の向きは、モデルの座標で見て変えない（腕を回しても、手の向きはモーションのまま）。
			//  - weightは効かせる度合い（0〜1）。0なら何もしない。途中の値は、今の位置とtargetの間へ届かせる。
			// 直前に作った姿勢（LateUpdate・Evaluateの結果の、骨の行列）を直接直して、SkinnedModelRendererへ渡し直す。
			// クリップの姿勢そのものは変えないので、次に姿勢を作り直すと消える。効かせたい間は、姿勢を作った後に毎回呼ぶ。
			// 手に持った物へ、もう片方の手を添える時に使う（物の位置は、利き手の骨の行列から決まるので、姿勢を作った後でないと分からない）。
			void ReachWithLimb(int upperBone, int middleBone, int endBone, const Vector3& target, float weight);

			// boneと、その先の全部の骨を、boneの位置を通るモデルの上向き（+Y）の軸まわりにradiansだけ回す（ねじる）。
			// 向きはTransformのヨーと同じ（モデルの前が-Zでも、ワールドで+Zから+Xへ回すと正）。
			// ReachWithLimbと同じく、直前に作った姿勢（骨の行列）を直接直してSkinnedModelRendererへ渡し直すので、次に姿勢を作り直すと消える。
			// 効かせたい間は、姿勢を作った後に毎回呼ぶ。脚はそのままに、上半身・首・頭だけを横へ向ける時に使う。
			void RotateBoneAroundUp(int bone, float radians);
			// boneと、その先の全部の骨を、boneの位置を通るaxis（モデルの座標の向き。長さ1）の軸まわりにradiansだけ回す。
			// 回る向きはMatrix4x4::CreateFromAxisAngleと同じ。RotateBoneAroundUpと同じく、直前に作った姿勢を直接直すので、
			// 効かせたい間は、姿勢を作った後に毎回呼ぶ。上半身を前後へ曲げる（狙う上下に合わせる）時などに使う。
			void RotateBoneAroundAxis(int bone, const Vector3& axis, float radians);

			// 時間を進めずに、今の状態で姿勢を作り直してSkinnedModelRendererへ渡す。
			// Playの直後、次のLateUpdateを待たずに姿勢を反映したい時に呼ぶ。
			void Evaluate();

			// --- シーンエディタの「モーション」の窓が使う物 ---
			const std::shared_ptr<Resource::SkinnedModelResource>& GetModel() const noexcept { return m_model; }
			int GetLayerCount() const noexcept { return static_cast<int>(m_layers.size()); }
			// レイヤーの再生位置（秒）と再生の速さ。
			float GetTime(int layer = 0) const noexcept { return IsValidLayer(layer) ? m_layers[layer].Time : 0.0f; }
			float GetSpeed(int layer = 0) const noexcept { return IsValidLayer(layer) ? m_layers[layer].Speed : 0.0f; }

			// 確かめ用の再生。始めると、元のレイヤー（再生位置・重み）には触らず、このクリップだけで全身の姿勢を作る。
			// 終えると元のレイヤーの姿勢へ戻る。ゲームが進むと（LateUpdateが呼ばれると）自動で終わる。
			// 始めた時は、今見えている姿勢から、SetPreviewFadeSecondsの秒数の慣性補間で移る（止まっていたとみなす）。
			void BeginPreview(std::shared_ptr<Resource::AnimationClipResource> clip);
			void EndPreview();
			bool IsPreviewing() const noexcept { return m_isPreviewing; }
			const std::shared_ptr<Resource::AnimationClipResource>& GetPreviewClip() const noexcept { return m_preview.Clip; }
			float GetPreviewTime() const noexcept { return m_preview.Time; }
			// 確かめ用の再生位置を秒で決める（移っている途中なら、移り終えた姿勢にする）。
			void SetPreviewTime(float seconds);
			// 確かめ用の再生をdeltaTime秒だけ進める。loopがfalseなら最後の姿勢で止まる。
			void AdvancePreview(float deltaTime, bool loop);
			// 確かめ用の再生を始める時に移る秒数。どのモーションを再生するか決めるComponentが、自分の切り替えの秒数を渡しておく。
			void SetPreviewFadeSeconds(float seconds) noexcept;

		private:
			// 骨ごとの、親から見た位置・回転・拡大率。
			struct LocalPose {
				std::vector<Vector3> Translations;
				std::vector<Quaternion> Rotations;
				std::vector<Vector3> Scales;
			};

			// 慣性補間の1本ぶんの差の縮み方。始めの差（正）と、その差が変わっていた速さから、終わる時に差・速さ・加速度が0になる5次式を作る。
			struct InertialCurve {
				float X0 = 0.0f;
				float V0 = 0.0f;
				float A0 = 0.0f;
				float A = 0.0f;
				float B = 0.0f;
				float C = 0.0f;
				float Duration = 0.0f;	// 差が0になるまでの秒数（0なら差は無い）
				void Set(float x0, float v0, float blendSeconds) noexcept;
				float Evaluate(float time) const noexcept;
			};
			// 骨ごとの、切り替えた時の差。位置と拡大率は差の向き、回転は差の回転軸に沿って縮める。
			struct InertialBone {
				Vector3 TranslationAxis = Vector3::Zero;
				Vector3 RotationAxis = Vector3::Zero;
				Vector3 ScaleAxis = Vector3::Zero;
				InertialCurve Translation;
				InertialCurve Rotation;
				InertialCurve Scale;
			};

			struct Layer {
				std::shared_ptr<Resource::AnimationClipResource> Clip;
				std::vector<int> TrackBones;	// クリップのトラックごとの、動かす骨の番号（骨が無ければ-1）
				std::vector<float> Mask;		// 骨ごとの、このレイヤーが効く度合い（0か1）
				int RootBone = -1;				// このレイヤーが上書きし始める骨（レイヤー0は-1）
				bool KeepsModelOrientation = false;	// RootBoneの向きを、モデルの座標での向きで合わせるか
				LocalPose Pose;					// 直前に作った、このレイヤーの姿勢（慣性補間の差を足した後。画面に出ている姿勢）
				LocalPose PreviousPose;			// その1フレーム前の姿勢（切り替えた時に、姿勢が動いていた速さを求める）
				float PreviousDeltaTime = 0.0f;	// PreviousPoseからPoseまでの秒数
				// 切り替えた後、まだ差を求めていない（次に姿勢を作る時に、新しいクリップの姿勢と比べて求める）。
				// 切り替えた直後にSetTimeで再生位置を決め直しても、決め直した位置の姿勢と比べられる。
				bool HasPendingTransition = false;
				LocalPose TransitionFrom;		// 切り替える直前の姿勢
				LocalPose TransitionFromPrevious;	// その1フレーム前の姿勢
				float TransitionDeltaTime = 0.0f;	// その2つの間の秒数（0なら、止まっていたとみなす）
				std::vector<InertialBone> Inertial;	// 骨ごとの、縮めている途中の差
				float FadeSeconds = 0.0f;		// 差を0まで縮める秒数
				float FadeElapsed = 0.0f;		// 切り替えてからの秒数
				float Time = 0.0f;
				float Speed = 1.0f;
				float Weight = 1.0f;
				bool Loop = true;
				bool HasPose = false;
				bool HasPreviousPose = false;
				bool IsFinished = false;
			};

			bool IsValidLayer(int layer) const noexcept {
				return layer >= 0 && static_cast<std::size_t>(layer) < m_layers.size();
			}
			void ResizePose(LocalPose& pose) const;
			void EvaluateLayer(Layer& layer);
			// 切り替えを始める。fromは切り替える直前の姿勢、fromPreviousはその1フレーム前（deltaTimeが0以下なら、止まっていたとみなす）。
			static void BeginTransition(Layer& layer, const LocalPose& from, const LocalPose& fromPrevious, float deltaTime, float blendSeconds);
			// 新しいクリップの姿勢（layer.Pose）と、切り替える直前の姿勢から、骨ごとの差と縮み方を求める。
			static void ComputeInertialOffsets(Layer& layer);
			// layer.Poseに、縮めている途中の差を足す。
			static void ApplyInertialOffsets(Layer& layer);
			// レイヤーの姿勢でのboneの「モデルの座標での向き」を、今の最終姿勢（boneより根の側）の上で再現する、親から見た回転を返す。
			Quaternion MakeRotationKeepingModelOrientation(const Layer& layer, int bone) const;
			// rootBoneと、その先の全部の骨（子・孫…）を、モデルの座標の点pivotを中心にrotationだけ回す。
			void RotateSubtree(int rootBone, const Vector3& pivot, const Matrix4x4& rotation);
			// クリップのトラックを、名前でこのモデルの骨へ対応させる。
			void BindTracks(Layer& layer, const Resource::AnimationClipResource& clip) const;

			SkinnedModelRenderer* m_renderer = nullptr;	// 同じGameObjectが所有する非所有参照。
			std::shared_ptr<Resource::SkinnedModelResource> m_model;
			std::vector<Layer> m_layers;
			// 確かめ用の再生（エディタ）。確かめている間は、このレイヤーだけで姿勢を作る。
			Layer m_preview;
			bool m_isPreviewing = false;
			float m_previewFadeSeconds = 0.1f;
			LocalPose m_finalPose;
			std::vector<Matrix4x4> m_modelMatrices;	// 骨ごとの、モデルの座標での行列
			std::vector<Matrix4x4> m_skinMatrices;	// 骨ごとの、Offset × モデルの座標での行列
		};
	} // namespace Component
} // namespace Engine
