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
		//  - クリップの切り替えは、切り替える直前の姿勢から新しいクリップへ、指定の秒数で混ぜる（クロスフェード）。
		//  - レイヤーを足すと、指定した骨から先だけを別のクリップで上書きできる（歩きながら上半身だけ構える、など）。
		// 位置は動かさない（Transformはゲーム側が動かす）。押し戻し後の状態で決めた動きを映すためLateUpdateで動く。
		// どのクリップを再生するかをLateUpdateで決めるComponentは、このComponentより先に追加すれば同じフレームに反映される。
		// 後に追加すると切り替えが1フレーム遅れるが、そのフレームの骨の行列（GetBoneModelMatrix）を読める
		// （手に物を持たせるComponentは、ずれないよう後に追加する）。
		class Animator : public Component {
		public:
			struct PlayOptions {
				// 前の姿勢から混ぜて切り替える秒数。0なら即座に切り替える。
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
			// mirrorがtrueなら、クリップの左右を映して当てる（右脚の動きを左脚へ、など）。効く骨ごとに、名前のLeftとRightを入れ替えた反対側の骨の
			// モデルの座標での向きを、体の左右（モデルのX）で映して、この骨の向きにする（骨盤から見た向きではなく、モデルの座標で映す）。
			// 左右の骨の向きの付け方の違いは、バインド姿勢から求めた直しで埋める。骨の長さは変えない。
			int AddLayer(const std::string& maskRootBone, bool keepModelOrientation = false, bool mirror = false);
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
			// 骨（とその先）を、骨の位置を中心に回して、モデルの座標での向きをrotationへ近づける（weightは0〜1。途中の値は今の向きとの間）。
			// 直前に作った姿勢を直接直す（ReachWithLimbと同じく、効かせたい間は、姿勢を作った後に毎回呼ぶ）。手のひらを床へ向ける、などに使う。
			void SetBoneModelRotation(int bone, const Quaternion& rotation, float weight);
			// 骨（とその先）を、骨の位置を中心に、モデルの座標の向きfromがtoへ重なる一番小さい回転で回す（weightは0〜1）。
			// 直前に作った姿勢を直接直す。膝が床へ潜る脚を、股関節を中心に外へ開いて持ち上げる、などに使う。
			void TurnBone(int bone, const Vector3& from, const Vector3& to, float weight);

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
			// 始めた時は、今見えている姿勢からSetPreviewFadeSecondsの秒数で混ぜる。
			void BeginPreview(std::shared_ptr<Resource::AnimationClipResource> clip);
			void EndPreview();
			bool IsPreviewing() const noexcept { return m_isPreviewing; }
			const std::shared_ptr<Resource::AnimationClipResource>& GetPreviewClip() const noexcept { return m_preview.Clip; }
			float GetPreviewTime() const noexcept { return m_preview.Time; }
			// 確かめ用の再生位置を秒で決める（混ぜている途中なら、混ぜ終えた姿勢にする）。
			void SetPreviewTime(float seconds);
			// 確かめ用の再生をdeltaTime秒だけ進める。loopがfalseなら最後の姿勢で止まる。
			void AdvancePreview(float deltaTime, bool loop);
			// 確かめ用の再生を始める時に混ぜる秒数。どのモーションを再生するか決めるComponentが、自分の混ぜる秒数を渡しておく。
			void SetPreviewFadeSeconds(float seconds) noexcept;

		private:
			// 骨ごとの、親から見た位置・回転・拡大率。
			struct LocalPose {
				std::vector<Vector3> Translations;
				std::vector<Quaternion> Rotations;
				std::vector<Vector3> Scales;
			};

			struct Layer {
				std::shared_ptr<Resource::AnimationClipResource> Clip;
				std::vector<int> TrackBones;	// クリップのトラックごとの、動かす骨の番号（骨が無ければ-1）
				std::vector<float> Mask;		// 骨ごとの、このレイヤーが効く度合い（0か1）
				int RootBone = -1;				// このレイヤーが上書きし始める骨（レイヤー0は-1）
				bool KeepsModelOrientation = false;	// RootBoneの向きを、モデルの座標での向きで合わせるか
				bool Mirror = false;				// クリップの左右を入れ替えて再生するか
				LocalPose Pose;					// 直前に作った、このレイヤーの姿勢
				LocalPose FadeFrom;				// 切り替える直前の姿勢。ここから今のクリップへ混ぜる
				float Time = 0.0f;
				float Speed = 1.0f;
				float Weight = 1.0f;
				float FadeSeconds = 0.0f;
				float FadeElapsed = 0.0f;
				bool Loop = true;
				bool HasPose = false;
				bool IsFinished = false;
			};

			bool IsValidLayer(int layer) const noexcept {
				return layer >= 0 && static_cast<std::size_t>(layer) < m_layers.size();
			}
			void ResizePose(LocalPose& pose) const;
			void EvaluateLayer(Layer& layer);
			// レイヤーの姿勢でのboneの「モデルの座標での向き」を、今の最終姿勢（boneより根の側）の上で再現する、親から見た回転を返す。
			Quaternion MakeRotationKeepingModelOrientation(const Layer& layer, int bone) const;
			// rootBoneと、その先の全部の骨（子・孫…）を、モデルの座標の点pivotを中心にrotationだけ回す。
			void RotateSubtree(int rootBone, const Vector3& pivot, const Matrix4x4& rotation);
			// クリップのトラックを、名前でこのモデルの骨へ対応させる。
			void BindTracks(Layer& layer, const Resource::AnimationClipResource& clip) const;
			// 骨ごとの反対側の骨と、左右を映した時の向きの直しを用意する（Init）。
			void SetupMirror();
			// 左右を映すレイヤーを、最終姿勢へ重ねる。
			void ApplyMirrorLayer(const Layer& layer);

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
			// 骨ごとの、名前のLeftとRightを入れ替えた反対側の骨（無ければ-1）と、左右を映した時の向きの直し。
			std::vector<int> m_mirrorBones;
			std::vector<Matrix4x4> m_mirrorCorrections;
		};
	} // namespace Component
} // namespace Engine
