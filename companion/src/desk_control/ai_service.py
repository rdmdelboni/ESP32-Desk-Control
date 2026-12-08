from __future__ import annotations

from dataclasses import dataclass

import httpx

from .config import AppConfig

TRANSLATION_DIRECTIONS: dict[str, tuple[str, str]] = {
    "pt-en": ("Portugues", "Ingles"),
    "en-pt": ("Ingles", "Portugues"),
    "pt-zh": ("Portugues", "Chines Simplificado"),
    "zh-pt": ("Chines", "Portugues"),
    "en-zh": ("Ingles", "Chines Simplificado"),
    "zh-en": ("Chines", "Ingles"),
}

TRANS_SHORT_LABEL: dict[str, str] = {
    "pt-en": "PT>EN",
    "en-pt": "EN>PT",
    "pt-zh": "PT>ZH",
    "zh-pt": "ZH>PT",
    "en-zh": "EN>ZH",
    "zh-en": "ZH>EN",
}


class AiServiceError(RuntimeError):
    """Erro amigavel para exibicao no TFT do ESP32."""


@dataclass
class AiService:
    config: AppConfig

    def _build_prompt(self, task: str, text: str, trans_dir: str) -> tuple[str, str]:
        if task == "revise":
            system = (
                "Voce e um editor de texto preciso. Corrija gramatica, ortografia e clareza "
                "preservando o idioma original e o significado. Retorne APENAS o texto revisado, "
                "sem explicacoes extras ou aspas."
            )
            return system, text

        if task == "translate":
            src, dst = TRANSLATION_DIRECTIONS.get(trans_dir, ("Portugues", "Ingles"))
            system = (
                f"Voce e um tradutor profissional de {src} para {dst}. "
                "Traduza de forma natural, fiel e precisa. Retorne APENAS o texto traduzido, "
                "sem comentarios adicionais."
            )
            return system, text

        if task == "explain":
            system = (
                "Voce e um assistente tecnico conciso. Se o conteudo for codigo, explique o que "
                "ele faz, possiveis riscos e pontos-chave em portugues. Se for um texto/artigo, "
                "faca um resumo claro em topicos curtos em portugues."
            )
            return system, text

        raise AiServiceError(f"Tarefa IA desconhecida: {task}")

    def run(self, task: str, text: str, model_provider: str | None = None, trans_dir: str | None = None) -> str:
        cleaned = text.strip()
        if not cleaned:
            raise AiServiceError("Sem texto selecionado")

        provider = (model_provider or self.config.ai_model).lower()
        direction = (trans_dir or self.config.trans_dir).lower()
        system_prompt, user_text = self._build_prompt(task, cleaned, direction)

        if provider == "deepseek":
            return self._call_deepseek(system_prompt, user_text)
        if provider == "claude":
            return self._call_claude(system_prompt, user_text)
        raise AiServiceError(f"Modelo nao suportado: {provider}")

    def _call_deepseek(self, system_prompt: str, user_text: str) -> str:
        if not self.config.deepseek_api_key:
            raise AiServiceError("Falta DEEPSEEK_API_KEY")

        url = f"{self.config.deepseek_base_url.rstrip('/')}/chat/completions"
        payload = {
            "model": self.config.deepseek_model,
            "messages": [
                {"role": "system", "content": system_prompt},
                {"role": "user", "content": user_text},
            ],
            "temperature": 0.2,
            "stream": False,
        }
        headers = {
            "Authorization": f"Bearer {self.config.deepseek_api_key}",
            "Content-Type": "application/json",
        }
        try:
            resp = httpx.post(url, json=payload, headers=headers, timeout=45.0)
            resp.raise_for_status()
        except httpx.HTTPStatusError as exc:
            raise AiServiceError(f"DeepSeek HTTP {exc.response.status_code}") from exc
        except httpx.HTTPError as exc:
            raise AiServiceError("Erro conexao DeepSeek") from exc

        data = resp.json()
        choices = data.get("choices") or []
        result = ""
        if choices:
            result = (choices[0].get("message", {}).get("content") or "").strip()
        if not result:
            raise AiServiceError("DeepSeek retornou vazio")
        return result

    def _call_claude(self, system_prompt: str, user_text: str) -> str:
        if not self.config.anthropic_api_key:
            raise AiServiceError("Falta ANTHROPIC_API_KEY")

        import anthropic

        client = anthropic.Anthropic(api_key=self.config.anthropic_api_key)
        message = client.messages.create(
            model=self.config.claude_model,
            max_tokens=2048,
            system=system_prompt,
            messages=[{"role": "user", "content": user_text}],
        )
        parts = [block.text for block in message.content if getattr(block, "type", "") == "text"]
        result = "\n".join(parts).strip()
        if not result:
            raise AiServiceError("Claude retornou vazio")
        return result
