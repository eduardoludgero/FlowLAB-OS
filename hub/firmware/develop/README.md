# firmware/develop

`guition-jc8012p4a1c-ota.json` e um placeholder para firmware gravado manualmente.

Ele declara o commit do build atual e, por isso, o dispositivo considera que ja esta
atualizado (nao baixa nada e nao mostra notificacao).

Ao recompilar e gravar um firmware novo, atualize `gitCommit` e `created` com os valores de
`build/build_info.json` do firmware. Manifestos reais de OTA sao gerados por
`Buildscripts/CDN/generate-firmware-files.py`.