//*****************************************************************************
// FILE:            WinMTROptions.h
//
//
// DESCRIPTION:
//   
//
// NOTES:
//    
//
//*****************************************************************************

#ifndef WINMTROPTIONS_H_
#define WINMTROPTIONS_H_



//*****************************************************************************
// CLASS:  WinMTROptions
//
//
//*****************************************************************************

class WinMTROptions : public CDialog
{
public:
	WinMTROptions(CWnd* pParent = NULL);

	void SetUseDNS(BOOL udns)		{ useDNS = udns;  };
	void SetInterval(double i)		{ interval = i;   };
	void SetPingSize(int ps)		{ pingsize = ps;  };
	void SetMaxLRU(int mlru)		{ maxLRU = mlru;  };
	void SetUseASN(BOOL uasn)		{ useASN = uasn;  };
	BOOL GetUseASN()				{ return useASN;  };

	double GetInterval()			{ return interval;   };
	int GetPingSize()				{ return pingsize;   };
	int GetMaxLRU()					{ return maxLRU;   };
	BOOL GetUseDNS()				{ return useDNS;     };

	enum { IDD = IDD_DIALOG_OPTIONS };
	CEdit	m_editSize;
	CEdit	m_editInterval;
	CEdit	m_editMaxLRU;
	CButton	m_checkDNS;
	CButton	m_checkASN;

protected:
	virtual void DoDataExchange(CDataExchange* pDX);

	virtual BOOL OnInitDialog();
	virtual void OnOK();

	afx_msg void OnLicense();

	afx_msg HBRUSH OnCtlColor(CDC* pDC, CWnd* pWnd, UINT nCtlColor);
	DECLARE_MESSAGE_MAP()
	
private:
	double   interval;
	int      pingsize;
	int		 maxLRU;
	BOOL     useDNS;
	BOOL     useASN;
};

#endif // ifndef WINMTROPTIONS_H_
