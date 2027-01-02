static void
CreateAdapterDevice()
{
    for (uint32_t DisplayOnly = 2; DisplayOnly-- && !RhiState->Dev;) {
        for (UINT i = 0;; ++i) {
            IDXGIAdapter1* Candidate = nullptr;
            if (RhiState->Factory->EnumAdapters1(i, &Candidate) == DXGI_ERROR_NOT_FOUND)
                break;

            DXGI_ADAPTER_DESC1 AdapterDesc{};
            Candidate->GetDesc1(&AdapterDesc);

            if (AdapterDesc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) {
                Candidate->Release();
                continue;
            }

            if (DisplayOnly) {
                IDXGIOutput* Output = nullptr;
                if (FAILED(Candidate->EnumOutputs(0, &Output))) {
                    Candidate->Release();
                    continue;
                }

                Output->Release();
            }

            if (SUCCEEDED(
                    D3D12CreateDevice(Candidate, D3D_FEATURE_LEVEL_11_0, IID_ID3D12Device, (void**)&RhiState->Dev))) {
                DLOG("Picked D3D12 device: %ls", AdapterDesc.Description);
                Candidate->Release();
                break;
            }

            Candidate->Release();
        }
    }
}
