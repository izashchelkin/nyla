static void
CreateAdapterDevice()
{
    IDXGIAdapter1* Adapter = nullptr;
    D3D12_CHECK(RhiState->Factory->EnumWarpAdapter(IID_IDXGIAdapter1, (void**)&Adapter));
    D3D12_CHECK(D3D12CreateDevice(Adapter, D3D_FEATURE_LEVEL_11_0, IID_ID3D12Device, (void**)&RhiState->Dev));
    DLOG("Picked D3D12 device: WARP");
    Adapter->Release();
}
